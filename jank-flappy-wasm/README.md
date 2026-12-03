# Jank's own flappy-bird example on wasm64, with the full runtime

The source file of [`jank/example/gui/flappy-bird`](https://github.com/jank-lang/jank/blob/15a4be957ebe655fd2ef1b9cc1c8221798c94fdd/example/gui/flappy-bird/src/org/jank_lang/example/flappy_bird.jank) is compiled **byte-for-byte unmodified**; the build copies it from `$JANK_SRC` and checks it with `cmp`. Its game functions run as written, using persistent maps and vectors, `update-in`, `reduce`/`reduced`, `volatile!`, destructuring, `def` at runtime and raygui. Only `-main`'s blocking loop is replaced, by a small browser driver ([`web.jank`](src/org/jank_lang/example/flappy_bird/web.jank)) that calls the same `start-game`, `step-frame` and `draw-frame!` once per animation frame. A [build option](#build-option-the-examples-own--main) runs the example's own `-main` instead, at the cost of a page twice the size.

**[Live demo](https://janky-bird-wasm.pages.dev)** · [`index.html`](index.html) is self-contained (6.9 MB, 1.49 MB gzipped) and opens from `file://`. It uses WebGL and 32-bit Wasm memory addressing; gameplay on iOS Safari has been confirmed by the project maintainer. Tap or click **New game**. Hold a finger on the game area (or hold Space) to lift; release to fall. After a crash, tap the game or press Enter to return to the menu. P pauses and resumes.

This differs from [`../emscripten-flappybird`](../emscripten-flappybird/), which ports a *different* game (raylib-jlt) with static pointer-free state and no `clojure.core`. Here, the browser runs the same game code as the desktop, with a browser driver in place of `-main`.

[`../vector-feedback/web`](../vector-feedback/web/) takes the same small-subset approach as `emscripten-flappybird`. The [repository README](../README.md#wasm-demos) compares the two approaches.

## What is in the page

| Part | Source | Notes |
|---|---|---|
| jank runtime, static flavour (no JIT) | the 126 sources in [`runtime-sources.txt`](runtime-sources.txt): jank's CMake common plus `*_static.cpp` lists | [`jank-wasm.patch`](jank-wasm.patch), 12 lines: `GC_THREADS` guards, no `clang/Interpreter/Value.h`, `process_path()` = `/`, no `pthread_tryjoin_np` |
| `clojure.core` | jank's `core.jank`, AOT-compiled to C++ by [`gen-core.jank`](gen-core.jank) | jank's installed binary only embeds core as a native load function; this emits it as 3.7 MB of C++ the same way `compile-module` does |
| folly (11 files), cpptrace | jank's submodule pins | cpptrace in "nothing" mode: exceptions print, but stack traces are empty |
| the example + [`web.jank`](src/org/jank_lang/example/flappy_bird/web.jank) | AOT via `jank --output-target cpp compile-module` | normal namespace loading: `web` `:require`s the example through jank's module loader |
| raylib 6.0, raygui 5.0 | the Clojars jars `org.jank-lang.commons/raylib-sys 2026.10-1` and `raygui-sys 2026.09-5` (desktop deps) | plus the existing [memory64 patch](../emscripten-flappybird/raylib-memory64.patch) |
| BDWGC | the [patched wasm64 collector](../vector-feedback/web/wasm/collector/README.md), no threads | |

[`main.cpp`](main.cpp) mirrors jank's generated AOT `main` (`aot/processor.cpp gen_entrypoint`). It calls `jank_init_static`, loads core, registers modules, then loads the driver namespace through the runtime.

## Differences from the desktop run

On the desktop, `-main` blocks in `(while (cpp/! (cpp/WindowShouldClose)) …)`. A browser tab can't block, so [`web.jank`](src/org/jank_lang/example/flappy_bird/web.jank) splits `-main` into `init!` (open the window, `start-game`) and `frame!` (one iteration of that loop body, calling the example's `step-frame` and `draw-frame!`). `main.cpp` calls `frame!` from `emscripten_set_main_loop`. `global-state` is updated with `alter-var-root` instead of a nested `def`; it is the same Var.

`init!` also trims every Var's metadata to `:dynamic`, `:private` and `:macro`. Docstrings, arglists and source positions are dropped; nothing in this build reads them, as there is no REPL or `eval`. The reason is [below](#garbage-collection-what-is-rooted-and-why-it-is-safe).

Not exercised in the default build: `-main` itself (see the [build option](#build-option-the-examples-own--main)) and the `(comment (future …))` block. Threads, `eval`, the REPL and the JIT are unavailable: `context_static.cpp` throws for `eval`/`compile`, and the collector is built without threads.

## Garbage collection: what is rooted, and why it is safe

Two facts about BDWGC on Emscripten decide this:

1. **Static data is not a root by default.** `gcconfig.h` defines `DATASTART == DATAEND` for Emscripten. All of jank's globals (`__rt_ctx`, each module's Var and constant slots) are therefore invisible to the collector. The first symptom was `__next_prime overflow` inside the `context` constructor, after its namespace map's buckets were collected. `main.cpp` registers `[__global_base, __heap_base)` with `GC_add_roots`, which is what the desktop collector discovers by itself. **Negative control:** without that line, a collection between core and module loading crashes the module load with `memory access out of bounds`.
2. **Optimized wasm locals are not scannable** (see the [integration probe](../vector-feedback/web/wasm/integration/README.md)). The collector is therefore disabled while jank code runs, and runs only *between* frames. At that point no jank frame is live, so everything reachable hangs off static data or the GC heap. A collection runs whenever 16 MiB have been allocated since the last one.

What was tried instead:

- Binaryen `--spill-pointers` aborts on memory64 (`getStackSpace: failed to find the stack pointer`, then `unhandled pointerType`). With a [small Binaryen patch](probes/#binaryen---spill-pointers) it works; see [`MAIN=spill`](#build-option-collecting-inside-frame-with---spill-pointers).
- An ASYNCIFY BDWGC build, which scans registers through `emscripten_scan_registers`, links but makes no progress for 20+ minutes on a 10-line probe. Asyncify scanning itself works on wasm64, but BDWGC's hook misses about half of the pointers because of an [alignment mismatch](../vector-feedback/web/wasm/collector/README.md#asyncify-local-scanning-on-wasm64). The [build option](#build-option-the-examples-own--main) uses it with a fix, but only at safe points.
- JSPI (`-sJSPI`) is no substitute. Emscripten 6.0.9's `emscripten_scan_registers` reads Asyncify's unwind buffer, which JSPI never fills, so the callback gets an empty or bogus range (`[0, 0)` on wasm32). On wasm64 it fails with a `NaN` to `BigInt` `RangeError`. JSPI suspends the wasm stack inside the engine, where linear-memory scanning can't reach it.

What a collection costs is marking the live heap; sweeping is under 1 ms. Most of that live heap was `clojure.core`'s Var metadata. The static runtime realizes it with `read-string` the first time `refer` checks `:private`, and that keeps a source-position map on every nested form ([upstream draft](../docs/upstream-issues/2026-12-02-jank-aot-var-metadata-size/)).

| Var metadata after `init!` | live after GC | reachable objects | GC pause, avg / max |
|---|---|---|---|
| as realized | 27 MB | 11.2 MB | 13.6–15.3 / 15–22 ms |
| same values, positions on nested forms removed | 37 MB | 12.6 MB | 19–22 / 22–26 ms |
| only `:dynamic`, `:private`, `:macro` (shipped) | 4.3 MB | 1.0 MB | 4.1–5.6 / 6–8.5 ms |

The middle row is the value-preserving fix proposed upstream, done from Jank code. On wasm it backfires: the rebuilt maps outlive the old ones in the 16 MiB between collections, and the result is more scattered. In a desktop AOT binary the same code shrinks reachable objects from 11.1 to 4.4 MiB, so it belongs in the runtime, not in an embedding.

The between-frame policy is a real limitation. A long computation in a single frame can only grow the heap, and an embedding has to know its safe points. It is not the general solution desktop jank has. See [what happens when one frame allocates too much](../vector-feedback/web/wasm/collector/long-frame-allocation.md), including measured heap and pause trade-offs and the simpler option of splitting work into batches.

## Browser target without the Memory64 feature

`MEMORY=lowered ./build` keeps the same wasm64 C++ object layout, 8-byte NaN-boxed references and patched BDWGC. At final link Emscripten `-sMEMORY64=2` applies Binaryen's `--memory64-lowering` and `--table64-lowering`. This sidesteps the [upstream wasm32 `oref` blocker](../docs/upstream-issues/2026-12-02-jank-wasm32-oref-pointer-width/) without changing Jank. It is **not** a wasm32 C++ build or an engine-managed heap. This is the default `./build` and produces the self-contained `index.html`. `MEMORY=native64 ./build` keeps the original addressing in `target/index-native64.html`. To get the exact pre-switch page without rebuilding, download the [native Memory64 `index.html`](https://raw.githubusercontent.com/jasalt/jankyard/260996cb3b1ca9724954161f289172e6c7dbd10b/jank-flappy-wasm/index.html) from [commit `260996c`](https://github.com/jasalt/jankyard/commit/260996cb3b1ca9724954161f289172e6c7dbd10b).

For separate HTML, JS and wasm files (e.g. to inspect the module), use:

```sh
SPLIT=1 ./build
python3 -m http.server --bind 127.0.0.1 --directory target 8000
# in another terminal
PAGE=http://127.0.0.1:8000/index-lowered.html node test.mjs /path/to/chromium
```

Binaryen 133 `wasm-dis target/index-lowered.wasm` reported `(memory $0 340 32768)` (i32 indices, 2 GiB maximum for this build) and an i32 `funcref` table. Chromium 153 passed the menu/score/pause/restart test with 10 collections. `SPLIT=1 MAIN=desktop GC_THRESHOLD=0 ./build` → `desktop-main-lowered.html` also passed (529 collections). This removes the **Memory64** browser requirement, not the WebGL, BigInt or other toolchain requirements. Linux JavaScriptCoreGTK 2.54.3 validated the **actual lowered game module**, while rejecting a minimal Memory64 control (see the [reproduction](probes/#compatibility-checks)). WebKitGTK MiniBrowser under Xvfb crashed initializing EGL before navigation completed; that is not a game pass or a Wasm validation failure. Separately, the project maintainer confirmed gameplay on iOS Safari. No large-heap test or comparative performance claim.

For the separate question of who owns references passed to JS, the [host-root probe](probes/) puts a real Jank string's token inside a WasmGC struct. The engine handle survives collection; the Jank allocation does not unless the embedding roots it. In contrast, [immediate i32 integers cross by value](probes/#which-values-can-cross-without-a-jank-root), and [scoped linear-stack slots](../vector-feedback/web/wasm/integration/README.md#can-the-generated-frame-own-its-roots) protect heap objects during tested calls if **each** allocating frame covers its own live references. See the [upstream limitations and workaround](../docs/upstream-issues/2026-12-03-jank-wasm-host-roots/).

## Build option: the example's own `-main`

`MAIN=desktop ./build` writes `desktop-main.html`, which runs the example's own blocking `-main` through `(apply -main args)`, as jank's generated `main` does. `web.jank` is still loaded, but only for `minimize-var-meta!`; its `init!` and `frame!` are unused.

- **Yielding:** the page is linked with `-sASYNCIFY` and `--wrap=WindowShouldClose`. Each time `-main`'s loop checks `WindowShouldClose`, the wrapper suspends the whole wasm stack until the next animation frame, then returns false. (raylib's own web version yields with `emscripten_sleep(12)`, a timer; that also worked, but showed 58–59 game frames per 60 rAF frames.) `SetTargetFPS` now runs; `CloseWindow` is still never reached, because the loop never ends.
- **Collecting:** `-main`'s locals are live while it is suspended, so the wrapper collects through `emscripten_scan_registers`. The spilled locals need a [4-byte-shifted second copy](../vector-feedback/web/wasm/collector/README.md#asyncify-local-scanning-on-wasm64) to be seen by BDWGC.

Measured with native Memory64 before switching the default to lowered memory (host load 1.5–5):

| | default (`web.jank` split) | `MAIN=desktop` |
|---|---|---|
| page | 6.6 MB (1.47 MB gzipped) | 12.1 MB (2.67 MB gzipped) |
| start → menu | 0.55–0.65 s | 1.16–1.34 s |
| frame rate / game frames per second | 60.2 / 60 | 60.1–60.3 / 60.0 |
| GC, 10 collections, avg / max | 2.5–3.6 / 3.8–5.9 ms | 3.9–4.8 / 5.6–9.6 ms |
| stress `GC_THRESHOLD=0` | ~540 collections, 3.3–4.1 ms avg | ~530 collections, 3.1–3.7 ms avg |
| full test passes | 10 of 10 | 26 of 27 |

The one `MAIN=desktop` failure timed out waiting for the second P to resume the game; 25 later runs passed. Its cause was not found. Several `MAIN=desktop` runs had one 33 ms frame, which has also been seen in the default build under load.

## Build option: collecting inside `frame!` with `--spill-pointers`

`MAIN=spill ./build` writes `spill-main.html`. It uses the same `web.jank` driver, but BDWGC stays enabled and collects whenever it decides to, including in the middle of `frame!`. The link runs Binaryen's `--spill-pointers`, which needs the [wasm64 patch](probes/#binaryen---spill-pointers) and `EM_BINARYEN_ROOT` pointing at the patched `wasm-opt`. `NOSPILL=1` builds the same page without the pass as a negative control.

Chromium 153, lowered memory, host load 0.3–1.8:

| | default | `MAIN=spill` | `MAIN=spill NOSPILL=1` |
|---|---|---|---|
| full test | passes | 7 of 7 (16 of 16 counting earlier link variants) | 0 of 4: init fails, ``Invalid call to `persistent_vector_sequence` with `1` args`` |
| page | 6.9 MB (1.49 MB gz) | 12.9 MB (2.04 MB gz) | 8.2 MB (1.63 MB gz) |
| start → menu | 0.44–0.58 s | 0.88–0.90 s | — |
| heap / collections over the test | 52.6 MB / 10 | 27.5 MB / 25 | — |
| GC avg / max | 3.0 / 4.1–4.3 ms | 3.0–3.8 / 9.9–16.5 ms | — |

The fps and slowest frame matched (60.2 fps, 16.8 ms). The spill build collects at any allocation, so it also covers a long single-frame computation, which the default can't. The costs are a bigger, slower-starting page, and pauses that land inside a frame. The 16.5 ms pause would take a whole frame by itself. Not shipped: it needs a patched toolchain, and it is conservative (see the probe's over-retention limits).

**Incremental variant:** `MAIN=spill INCREMENTAL=1 ./build` adds `GC_enable_incremental()` (default dirty bits, so no write barriers needed). Interleaved A/B, Chromium 153: max stopped pause drops from 10–15 ms to **2.3–2.9 ms**, still 60 fps, at +50–90 ms startup and slightly more heap growth. On the stress probe it's also 20–30% faster overall (4.8–5.1 s vs 6.2–6.9 s). The explicit-dirty-bit mode (`GC_set_manual_vdb_allowed(1)`) is **not usable** without write barriers: it hangs jank during core load because jank's C++ runtime mutates pointers behind the incremental marker. See the [probe details](probes/#incremental-marking-what-works-what-doesnt).

## Build option: incremental slices between frames, without spill

`MAIN=incremental ./build` writes `incremental.html`. It needs **no patched Binaryen** and uses the normal `web.jank` frame driver. GC remains disabled during `frame!`; marking advances with `GC_collect_a_little()` at frame boundaries, and the driver briefly enables GC every 120 frames to finish the cycle. Default VDB makes this correct without write barriers. `GC_SLICE_MS`, `GC_SLICE_RATE` and `GC_SLICE_FINISH` override the 1 ms initial-mark limit, marking rate of 2000 and finish interval.

Three interleaved comparisons, using the tested `rate=2000, finish=120` configuration:

| | default | incremental slices |
|---|---:|---:|
| full test | passes | 3/3, plus 1/1 `GC_THRESHOLD=0` |
| page | 6,913,041 bytes (1,491,236 gz) | 6,913,949 bytes (1,491,741 gz) |
| frame rate / slowest frame | 60.2 fps / 16.8 ms | 60.2 fps / 16.8 ms |
| heap after test | 52.6 MB | 94.8 MB |
| collections | 10 complete | 3 cycles in 384–385 slices |
| maximum collection or complete slice call | 4.3–5.3 ms | 4.2–7.2 ms |
| total measured GC time | 27.5–31.8 ms | 24.1–38.0 ms |

The stress run completed four cycles in 535 slices, with a 5.5 ms maximum slice. Startup had no consistent difference. **This gives no useful pause improvement and retains more memory, so it is not the default.** A naive one-call-per-frame version simply finished each whole collection; spreading cycles required the more elaborate disabled-marking/enabled-finish driver and still did not win. See the [configuration results](probes/#between-frame-incremental-slices-without-spill).

## Measured (Chromium 153, headless SwiftShader, this machine)

| | value |
|---|---|
| start → menu (Wasm compile, jank init, core + modules load, window) | 0.64–0.91 s |
| frame rate while the autopilot plays | 59.7–60.3 fps (rAF-capped) |
| heap / collections over one test (~10 s) | 52.6 MB heap, 4.3 MB live; ~220 MiB allocated in total; 10 collections, 4–6 ms average, ≤ 8.5 ms worst (13 ms once under host load) |
| stress mode `GC_THRESHOLD=0` (collect after *every* frame) | passes; ~540 collections, 3.3–4.1 ms average |
| clean build / incremental relink | 3 min 40 s on 8 threads / ~40 s |

The game allocates on the order of 17 MiB/s, since every frame rebuilds a 100-column vector of maps. With a 16 MiB threshold, that is about one collection per second. `frame!` takes about 2 ms, so a frame plus a 4–8 ms collection stays inside the 16.7 ms budget. Before the metadata trim it went over the budget in 4–9 of ~540 frames. The test reports the slowest rAF interval. An occasional 33 ms frame shows up equally with and without the trim, and more often when the host is loaded, so it isn't attributed to GC. The collector is not incremental here: this BDWGC build has no dirty-page tracking, so a slice re-marks everything.

Not measured: the native binary's frame time under the same load, real GPUs, or browsers other than Chromium.

## Build and test

Requires the same host jank (`15a4be957` checkout + install), Emscripten 6.0.9 and patched BDWGC as [`../emscripten-flappybird`](../emscripten-flappybird/README.md#build-and-test), plus curl, git and unzip:

```sh
export JANK=/path/to/bin/jank INC=/path/to/lib/jank/0.1/include
export JANK_SRC=/path/to/jank-checkout GC_SRC=/path/to/patched-bdwgc
export GC_LIB=/path/to/wasm64-build/libgc.a EM_CACHE=/path/to/writable/emcache
./build                         # first run fetches the pins and compiles ~170 objects
node test.mjs /path/to/chromium
TOUCH=1 node test.mjs /path/to/chromium   # tap New game, fly by touch, tap after a crash
GC_THRESHOLD=0 ./build && node test.mjs /path/to/chromium   # stress: collect every frame
MAIN=desktop ./build && PAGE=desktop-main.html node test.mjs /path/to/chromium  # the example's own -main
MAIN=incremental ./build && PAGE=incremental.html node test.mjs /path/to/chromium  # slices between frames
EM_BINARYEN_ROOT=... MAIN=spill ./build && PAGE=spill-main.html node test.mjs /path/to/chromium  # GC inside frame!
```

[`test.mjs`](test.mjs) opens `index.html` over `file://` and drives it only with real CDP mouse and key events:

1. Click raygui's "New game" button.
2. Hold Space to reach score 300 (an autopilot decides *when*).
3. P pauses (asserts the bird is frozen), then P resumes.
4. Let the bird crash, then ENTER returns to the menu.

`jank_test_state` in `main.cpp` reads `global-state` through `clojure.core/get-in`; it never writes game state. Screenshots go to `target/web-*.png`. They match the native build of the same example under Xvfb, apart from font antialiasing.
