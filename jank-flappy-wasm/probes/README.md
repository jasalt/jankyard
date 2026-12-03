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

[`alloc-stress.cpp`](alloc-stress.cpp) runs `(count (into #{} (map str (range n))))` and then sums the string lengths, all in AOT `clojure.core`, so the live set is held only by wasm locals and the C stack while it runs. Pauses are timed with `GC_set_on_collection_event`. Lowered memory, Node 24, n = 500,000 (n = 200,000 for `bdwgc`, which crashes either way):

| Build / mode | Result | Time | Peak heap | Collections | GC total / max pause |
|---|---|---:|---:|---:|---:|
| plain, `off` (no collection) | correct, 4/4 | 1.8–2.6 s | 802 MiB | 0 | — |
| plain, `bdwgc` (collector enabled, no local scan) | `null function or function signature mismatch`, 3/3 | — | — | — | — |
| Asyncify, `off` | correct, 5/5 | 3.2–4.0 s | 802 MiB | 0 | — |
| Asyncify, `async` | correct, 5/5 | 10.9–12.0 s | 314 MiB | 51 | 7.6–8.4 s / 290–360 ms |
| `--spill-pointers`, `off` | correct, 6/6 | 2.0–2.8 s | 802 MiB | 0 | — |
| `--spill-pointers`, `bdwgc` | correct, 9/9 | 5.2–6.9 s | 275 MiB | 50 | 3.5–4.4 s / 190–280 ms |

`bdwgc` crashing in the plain build is the negative control: BDWGC alone doesn't see wasm locals. Interpreting the crash as a collected object's vtable being reused is an inference.

### Asyncify scan at allocation

[`alloc-gc.cpp`](alloc-gc.cpp) wraps the `GC_malloc` family (`-Wl,--wrap=...`). After 16 MiB of allocation it uses Asyncify's `emscripten_scan_registers` to spill locals and collects with them as extra roots (shifted double copy, as in `MAIN=desktop`). It works without compiler changes, but Asyncify costs about 1.7× before any collection (3 interleaved pairs at load < 1: 1.84–1.87 s vs 3.18–3.23 s) and nearly doubles the wasm (9.0 vs 4.8 MB). Every caller of a wrapped allocator becomes an unwind point.

### Binaryen `--spill-pointers`

The pass stores every live pointer-typed local to a shadow-stack frame around each call, so plain BDWGC finds them when it scans the C stack. No Asyncify, no allocator wrapper: `GC_enable` and let BDWGC collect when it wants.

Stock Binaryen cannot do this for jank:

- **Memory64:** `getStackSpace` handles only an i32 stack pointer (`WASM_UNREACHABLE("unhandled pointerType")`). Seen with Binaryen 133 and still present on `main` (`ec93a4a`, 2026-12-03).
- **Lowered memory:** the pass takes the pointer type from `memories[0]->addressType`. Emscripten runs `--memory64-lowering` before `BINARYEN_EXTRA_PASSES`, so it would spill i32 locals while jank's references are i64.
- **Names:** it finds `__stack_pointer` by name only, so the link needs `--profiling-funcs` (`Fatal: getStackSpace: failed to find the stack pointer` otherwise). Pass `--strip-debug` after it.

[`binaryen-spill-pointers-wasm64.patch`](binaryen-spill-pointers-wasm64.patch) (28 lines, against `main`) takes the pointer type from `__stack_pointer`, builds the i64 frame arithmetic, and wraps the spill address to i32 when memory was lowered. `main` also has [#9432](https://github.com/WebAssembly/binaryen/pull/9432), which fixes [#9307](https://github.com/WebAssembly/binaryen/issues/9307): earlier call operands waiting on the value stack weren't spilled. That is the same `(f (alloc) (collect))` shape as our [nested-operand probe](../../vector-feedback/web/wasm/integration/README.md). An earlier build of the patch on Binaryen 133 also passed the stress probe.

```sh
git -C binaryen apply $PWD/probes/binaryen-spill-pointers-wasm64.patch
cmake -G Ninja -S binaryen -B binaryen/build -DBUILD_TESTS=OFF && ninja -C binaryen/build wasm-opt
mkdir -p broot && ln -s $PWD/binaryen/build/bin broot/bin   # other tools: link in the stock ones
EM_BINARYEN_ROOT=$PWD/broot em++ ... --profiling-funcs -sBINARYEN_EXTRA_PASSES=--spill-pointers,-O2,--strip-debug
```

Measured (Node 24, 3 interleaved rounds, host load 1–3.9):

- **Correct** in both native Memory64 and lowered builds, with collections inside `clojure.core`.
- **Cost without collecting:** 3–10% over plain (vs ~70% for Asyncify).
- **Size:** 9.2 MB wasm, 1.22 MB gzipped, against 4.8 / 0.92 MB plain and 8.9 / 1.74 MB for Asyncify. Without the `-O2` after the pass it was 10.1 / 1.99 MB.
- **Pauses** are still full stop-the-world marks of the live heap, up to 280 ms here.

Limits that remain:

- **Conservative and over-retaining.** In the [integration probe](../../vector-feedback/web/wasm/integration/README.md) the pass kept unrooted arguments and nested temporaries alive (the omit-slot, native-unrooted and nested cases that fail without roots all passed). The release checks then failed (`finalized=5`, expected 7 or 15): stale spill slots keep dead values alive until overwritten.
- **Not thrown values.** `catch-value` and `finally-in-flight` still lost the value (`finalized=6`). With the exception-storage roots linked as well, `catch-value` passed, while `finally-in-flight` failed its release check (`finalized=4`), again over-retention.
- **Every i64 local is a candidate**, including plain integers and doubles' bit patterns, so more spill stores than a pointer-precise compiler would emit.
- **Collection only at allocations** and no incremental marking (BDWGC's `DEFAULT_VDB` has no write barrier on wasm).

### Incremental marking: what works, what doesn't

For the workload that needs collection before a frame returns, see [When one frame allocates too much to wait for a frame boundary](../../vector-feedback/web/wasm/collector/long-frame-allocation.md).

Two distinct incremental configurations of the same stock libgc (`GC_set_manual_vdb_allowed` is a runtime switch, no rebuild needed):

| Config | Stress probe (n=500k, Node 24, lowered, spill build) | Game (Chromium 153) |
|---|---|---|
| stop-the-world (`bdwgc`) | 6.2–6.9 s, 55 cycles, max stopped pause 208–245 ms | passes; max 10–15 ms |
| `auto` = `GC_enable_incremental()`, default VDB (every page dirty, so correct without barriers) | **4.8–5.1 s, 34 cycles, max stopped pause 1.9–2.1 ms** | 5/5 passes; **max stopped pause 2.3–2.9 ms**, 60 fps |
| `manual` = `GC_set_manual_vdb_allowed(1)` + incremental (explicit dirty bits) | **hangs >900 s inside `jank_load_clojure_core`**, no further GC events after the first cycle | — |

Why `manual` hangs: with explicit dirty bits, only `GC_dirty()`/`GC_end_stubborn_change()`/`GC_ptr_store_and_dirty()` (plus a few allocator-internal paths) mark pages for re-scanning. Jank's C++ runtime — immer containers, `make_box`, transients, object constructors — stores pointers **without any barrier**, so during incremental marking live objects reachable only through freshly mutated pages get swept. The load then corrupts/spins. Raw-C control (`GC_malloc` linked list + atoms, 200k allocs) works in both modes, which is consistent: it holds roots on the stack and mutates nothing behind the marker.

**The useful result:** default-VDB incremental (`INCREMENTAL=1 MAIN=spill ./build`) already cuts the worst *stopped* pause on the game from ~10–15 ms to ~2.5 ms, and is 20–30% faster on the allocation-heavy stress probe, at the cost of slightly slower startup (+50–90 ms) and a bit more heap growth. It needs no write barriers because every page is treated as dirty. Caveats:

- The public `GC_set_on_collection_event` only brackets each cycle's *stopped* phase, so incremental slices between events are invisible to it. "Max stopped pause" is exactly what is measured; total GC wall time per cycle is not exposed. The 4.8 s vs 6.9 s total-runtime improvement is the honest whole-cycle signal.
- True `MANUAL_VDB` (only actually-dirty pages rescanned) is the right next step for efficiency, but it **requires real write barriers** at every jank store. Candidate implementation: a Binaryen pass inserting a `GC_dirty` import after pointer stores, or C++-level barriers in immer/box code. Until that exists, `manual` mode is a proven-corrupt configuration.

### Between-frame incremental slices without spill

`MAIN=incremental` tests whether the shipping build can divide its collections across frames without any Binaryen patch. The frame-boundary root invariant is unchanged. Two implementation details were necessary:

- With the default 15 ms stopped-mark limit, each `GC_collect_a_little()` finished the game's entire 3–5 ms collection. Ten calls produced ten collections: no spreading.
- A 1 ms limit with up to 1000 stopped-mark attempts produced short calls but **zero completed cycles** in the 10-second test. Enabling GC every frame repeatedly restarted stopped marking. The final driver marks with `GC_dont_gc` set, then enables GC periodically to finish. It counts cycles by `GC_get_gc_no()` transitions because collection events omit ordinary incremental cycles.

Configuration sweep, one Chromium run each; `rate` is BDWGC's `GC_set_rate`, `finish` is how often the driver enables a finishing slice:

| Configuration | Cycles / slices | Heap | Maximum complete slice | Total slice time |
|---|---:|---:|---:|---:|
| naive default 15 ms, enabled every frame | 10 / 10 | 52.8 MB | 5.6 ms | 31.5 ms |
| 1 ms, rate 10, 1000 retries | 0 / 533 | 220.4 MB | 1.0 ms | 2.4 ms |
| 1 ms, rate 100, 1000 retries | 0 / 531 | 220.4 MB | 1.3 ms | 7.0 ms |
| 1 ms, rate 1000, 1000 retries | 0 / 534 | 220.8 MB | 3.6 ms | 84.2 ms |
| disabled marking, rate 1000, finish 60 | 4 / 314 | 78.0 MB | 8.3 ms | 59.7 ms |
| disabled marking, rate 2000, finish 60 | 5 / 329 | 69.6 MB | 6.6 ms | 46.4 ms |
| disabled marking, rate 2000, finish 120 | 3 / 384 | 94.8 MB | 5.2 ms | 32.2 ms |
| disabled marking, rate 2000, finish 240 | 1 / 495 | 136.7 MB | 4.4 ms | 14.1 ms |

Rates 10 and 100 also completed no cycles with the disabled-marking driver at finish 60. Rate 2000 and finish 120 was selected for three direct comparisons with the default: it passed 3/3 plus a `GC_THRESHOLD=0` run, but maximum slice time was 4.2–7.2 ms versus 4.3–5.3 ms for ordinary full collections, and heap was 94.8 versus 52.6 MB. Longer cycles reduce GC work only by retaining more garbage. **No configuration improved the shipping build's pause/memory balance; it remains the default.**
- **Patched toolchain.** Needs a rebuilt `wasm-opt`. Not offered upstream from here.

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
