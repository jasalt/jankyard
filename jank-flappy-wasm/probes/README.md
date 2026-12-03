# Host roots at the WasmGC / linear-memory boundary

From `jank-flappy-wasm/`, after `./build`, in the same Emscripten/collector environment (plus Binaryen 133 `wasm-as` on PATH and Node 24):

```sh
mkdir -p target/probes
em++ -m64 -O2 --profiling -fexceptions -I"$GC_SRC/include" -Itarget/runtime/include/cpp \
  probes/host-root.cpp target/obj/*.o "$GC_LIB" -sALLOW_MEMORY_GROWTH \
  -sSTACK_SIZE=4MB -sMODULARIZE -sEXPORTED_FUNCTIONS=_main,_jank_integer_create,_jank_to_integer \
  -sENVIRONMENT=node -o target/probes/root.cjs
wasm-as --enable-gc --enable-reference-types probes/handle.wat -o target/probes/handle.wasm
node probes/host-root.cjs target/probes/root.cjs target/probes/handle.wasm
```

Expected finalizer counts: `2/2`, `1/2`, `1/2` before release; `3/3` after release in all three cases. A heap-growth warning during GC-disabled startup is expected. See the [diagnosis and limits](../../docs/upstream-issues/2026-12-03-jank-wasm-host-roots/).

## Which values can cross without a Jank root?

```sh
wasm-as --enable-gc --enable-reference-types probes/managed-number.wat -o target/probes/number.wasm
node --expose-gc probes/managed-number.cjs target/probes/root.cjs target/probes/number.wasm
```

The WasmGC module imports the real Jank `jank_integer_create` / `jank_to_integer` functions. Its engine-managed struct stores the returned i64 **by value**. Five signed i32 inputs, including both endpoints, had Jank's immediate `0xfff9` tag and round-tripped exactly after a BDWGC collection (unreachable control finalized) and a requested Node GC. No per-value retaining slot. The i32 input type is deliberate: widening this to arbitrary Jank integers would include heap boxes. The string control above demonstrates why storing their bits is insufficient. This tests a scalar ABI between modules, not a way to store engine refs inside a Jank vector or transparently migrate its elements. For live heap values *inside* allocating calls see the [two-frame AOT root experiment](../../vector-feedback/web/wasm/integration/README.md#can-the-generated-frame-own-its-roots).

## Native memory owned by collected objects

[`native-leak.cpp`](native-leak.cpp) calls the AOT `clojure.core` functions 20,000 times per round through the C API. Between rounds, with the collector enabled only then (as in the game), it collects and prints dlmalloc's `mallinfo().uordblks`. Build with the game's runtime flags (`base` in [`../build`](../build), including `-include jank/prelude.hpp` and cpptrace headers), then `node target/probes/leak.cjs <hash-map|ex-info|re-pattern> [finalize]`:

| Call | malloc MiB after 20k → 80k | Same with destructor finalizer |
|---|---|---|
| `hash-map` (control) | 0.26 → 0.26 | 0.26 → 0.26 |
| `ex-info` | 0.87 → 2.70 (~32 B each) | 0.26 → 0.26 |
| `re-pattern` | 13.08 → 51.53 (~670 B each) | 0.26 → 0.27 |

The GC heap was flat within each run. The wasm build leaks like desktop ([upstream draft](../../docs/upstream-issues/2026-12-03-jank-gc-objects-leak-native-memory/)). `ex-info` costs less per object here because cpptrace is built with `CPPTRACE_UNWIND_WITH_NOTHING`, so the trace is empty. The flappy-bird example creates neither object. One run each in Node 24.

## Collecting inside running Jank code

[`alloc-stress.cpp`](alloc-stress.cpp) runs `(count (into #{} (map str (range n))))` and then sums the string lengths, all in AOT `clojure.core`, so the live set is held only by wasm locals and the C stack while it runs. [`alloc-gc.cpp`](alloc-gc.cpp) wraps the `GC_malloc` family (`-Wl,--wrap=...`). After 16 MiB of allocation it uses Asyncify's `emscripten_scan_registers` to spill locals and collects with them as extra roots (shifted double copy, as in `MAIN=desktop`). Lowered memory, Node 24, n = 500,000 (n = 200,000 for `bdwgc`, which crashes either way):

| Build / mode | Result | Time | Peak heap | Collections | GC total / max pause |
|---|---|---:|---:|---:|---:|
| plain, `off` (no collection) | correct, 4/4 | 1.8–2.3 s | 802 MiB | 0 | — |
| plain, `bdwgc` (collector enabled, no local scan) | `null function or function signature mismatch`, 3/3 | — | — | — | — |
| Asyncify, `off` | correct, 5/5 | 3.2–4.0 s | 802 MiB | 0 | — |
| Asyncify, `async` | correct, 2/2 | 11.1–12.0 s | 314 MiB | 51 | 7.8–8.4 s / 300–333 ms |

So allocation-time collection can work on wasm without compiler changes, but these hard limits remain:

- **Asyncify costs about 1.7× before any collection** (3 interleaved pairs at load < 1: 1.84–1.87 s vs 3.18–3.23 s). It also nearly doubles the wasm size (9.0 vs 4.8 MB).
- **Pauses are full stop-the-world marks** and grow with the live heap, up to 333 ms here. A single game frame cannot hide that. Incremental marking needs a write barrier, and BDWGC's `DEFAULT_VDB` does not provide one on wasm.
- **Collection only happens at allocations.** It cannot interrupt a loop that doesn't allocate, and every caller of a wrapped allocator becomes an Asyncify unwind point.

`bdwgc` crashing is the expected negative control: BDWGC alone doesn't see wasm locals. Interpreting the crash as a collected object's vtable being reused is an inference. The flappy-bird game avoids all of this by collecting between frames, where live data hangs off roots it registers.

## Compatibility checks

After `SPLIT=1 ./build`, from the same directory:

```sh
mkdir -p target/probes
for kind in i32 i64; do
  printf '(module (memory %s 1))\n' "${kind/i32/}" >target/probes/$kind.wat
  wasm-as --enable-memory64 target/probes/$kind.wat -o target/probes/$kind.wasm
done
python3 probes/jsc-validate.py target/probes/{i32,i64}.wasm target/index-lowered.wasm
```

Linux JavaScriptCoreGTK 2.54.3: `True`, `False`, `True`. This tests validation only, not host imports, WebGL or gameplay. To test startup with a working graphical WebKitGTK environment, serve `target/`, start `WebKitWebDriver --port=4444` and run `python3 probes/webkit-menu.py http://localhost:4444 http://localhost:8000/index-lowered.html`. Our MiniBrowser 2.52.6/Xvfb attempt stopped at `Could not create default EGL display: EGL_BAD_PARAMETER`.
