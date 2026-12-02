# Offline Wasm web demo

Open **`index.html` directly in a modern browser**. No server, network access, npm, COOP/COEP headers, installation, fonts or external assets are needed. The committed page contains HTML, CSS, JavaScript, the Slipstream-generated motif and embedded Wasm. Its only external inputs are the pointer, keyboard and system font. A static host works too (`python3 -m http.server` from this directory), but is optional.

**Opt-in WebGL:** open `index.html#webgl` (reload if adding the fragment to an open page). `webgl.js`, inlined at build time, uploads the Jank-generated contours once and projects them in a vertex shader using the same Wasm history. It draws additive one-pixel lines, not the Canvas renderer’s variable-width strokes or Jolt’s distance fields. Canvas remains the default and is used if no WebGL context is available. Neither renderer executes Jank in the browser.

For the runtime split and future Jank-first design constraints, see [boundary.md](boundary.md). For measured host/Wasm experiments and rejected alternatives, see [wasm/performance.md](wasm/performance.md).

## Run / test

From `jankyard/vector-feedback`:

```sh
# Rebuild after changing the Jank model/motif or C simulation.
JANK=/path/to/jank CLANG=/path/to/clang web/build

node web/parity.mjs                 # Node >= 22
node web/test.mjs /path/to/chromium # Canvas rendering and controls
node web/test.mjs /path/to/chromium webgl # requires Chromium with SwiftShader
```

`web/build` uses host Jank, the sibling Slipstream source and a `clang` with wasm32 support. It re-emits `web/index.html` with fresh assets; the generated page should be committed. With Nix Jank on Fedora, use its store path rather than a `target/jank-sys` wrapper: there is no Qt here, and the wrapper is for native builds only. `assets.jsonl` and `witness.json` remain under `target/web`.

The browser test checked a real non-empty canvas, pause, tail resizing and reset. The HUD reports requestAnimationFrame/render frequency over wall-clock intervals, not the fixed 60 Hz simulation. Hidden tabs reset the measurement and timing baseline; `dt` is clamped to 100 ms to prevent catch-up spirals. On the measured headless Chromium run it reported 60.0 FPS. This is not a universal performance guarantee.

## What runs in the browser

* **Jank and Slipstream run at build time**, producing the same source contour samples used by Qt and a parity witness from `feedback.model`. They do not run in the browser.
* `web/model.c` is a freestanding wasm32 counterpart to the small numerical simulation: camera parameters, input transitions and a packed `78 * 9` matrix history. Its camera defaults match `feedback.model`. The exported operations are `reset`, `control`, `advance`, `origin`, `matrices`, `seconds`, `depth` and `isPaused`. `origin` locates age zero in the fixed-capacity ring; JavaScript adds one conditional wrap per visited matrix rather than crossing the Wasm boundary for each matrix.
* JavaScript maps Slipstream's line segments through those matrices, clips segments at the projective horizon, and strokes them on a DPR-aware Canvas 2D surface. Pointer/keyboard behavior matches the Qt desktop version. No shadow DOM or COEP-dependent memory is used.

## Toolchain investigation and recommendation

**Use bare wasm32 for this demo, not a browser build of the Jank runtime.** The module is roughly **2 KiB**, has no allocator, no WASI imports and only imports JavaScript `sin` and `cos`. The geometry loop stays in JavaScript, while the entire history is read with one shared typed-array view per frame. This is a deliberately scoped web implementation, not a claim that arbitrary Jank AOT programs now target Wasm.

The native AOT probe was performed with local Jank 0.1-alpha (`15a4be957`):

```sh
jank --target-dir /tmp/feedback-aot --module-path src \
  --output-target cpp compile-module feedback.model
```

This generated C++, but its host LLVM and libjank cannot simply be linked into Wasm. `jank::runtime::detail::is_tagged_small_real` casts a `void *` to `u64` with `std::bit_cast` (oref.hpp). The same probe with Clang `--target=wasm32` fails because the sizes are **4 versus 8 bytes**. Jank's NaN-boxed representation is 64-bit; wasm32 needs a runtime representation change, not just compiler flags.

The emitted `feedback/model.cpp` calls runtime functions such as `jank_ns_intern_c` and builds `jank_var`, `jank_vec` and closures. AOT removes the need to compile *this module* in the browser, not the need to load it into a target runtime. To isolate the first ABI failure without mixing native C++ headers into the target sysroot, reproduce the operation from `compiler+runtime/include/cpp/jank/runtime/oref.hpp` with Clang’s freestanding bit-cast intrinsic:

```sh
for target in wasm32 wasm64; do
  echo 'unsigned long long bits(void *p){return __builtin_bit_cast(unsigned long long,p);}' |
    clang++ --target="$target" -std=c++20 -x c++ -fsyntax-only -
done
```

With Clang 21.1.8 the wasm32 compilation fails (`4 vs 8 bytes`); wasm64 accepts **only this width check**. Zero-extending a 32-bit pointer is not a fix: `oref` also stores inline doubles and high-bit pointer/integer tags in that slot, and its collector must recognize tagged heap roots. For wasm32 a possible port is a 64-bit **value word** independent of pointer width, with corresponding changes to codegen, the runtime ABI and GC scanning. For wasm64 the next milestone would be a target runtime that allocates, retains and collects tagged objects and loads an AOT module in a memory64-capable engine. Neither milestone requires WebGL. A [follow-up memory64 probe with Emscripten and Zig](wasm/memory64.md) ran both toolchains’ 64-bit controls in Node and compiled a small Jank AOT module to a Wasm object. The pinned BDWGC explicitly rejects wasm64 during compilation; no target libjank ran the module.

| Approach | Assessment |
| --- | --- |
| **Emscripten** | Good for a self-contained C/C++ simulation and Canvas API if desired. For **Jank AOT**, it must supply target-compatible libjank, Boehm GC, C++ dependencies and CppInterop support. The reported Emscripten experiment built libraries but was unusable; wasm64/BDWGC was the blocker. Qt would additionally need its own Wasm Qt 6 build, not Fedora's native Qt. |
| **Zig `c++` wasm target** | A convenient cross compiler and sysroot, not a Jank compatibility layer. It does not repair 64-bit NaN boxing or provide BDWGC/WasmGC. A Zig build would need the same target runtime and dependency work as Emscripten, plus browser APIs/WASI packaging. |
| **Bare Clang + wasm-ld, chosen here** | Smallest viable path for this fixed simulation. No WASI, pthreads, exceptions, GC or external runtime. The HTML embeds the finished module, avoiding fetch/CORS and MIME issues under `file://`. Jank remains authoritative through generated assets and parity tests. |
| **Future native-Jank WasmGC route** | Potential upstream replacement, but not an available implementation here. It requires separating or replacing BDWGC and solving the 64-bit object representation (or a supported wasm64 target) throughout Jank. The Slack discussion confirms this remains exploration. Cpptrace can be optional or updated; it was not the primary blocker in this assessment. |

The Jolt original could ship Chez as its browser runtime. Reusing that route would not demonstrate a working Jank-to-Wasm port. This design instead keeps the browser artifact tiny, testable and immediately usable while honestly limiting the Jank boundary to asset generation.
