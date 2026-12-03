# Single-threaded memory64 collector probe

**Candidate: BDWGC itself.** Upstream [3f4e077](https://github.com/bdwgc/bdwgc/commit/3f4e077edb2496bfd14e625f3a440f38caac458a) selects a 64-bit word size on wasm64. Its patch applies cleanly to the collector pinned by Jank `15a4be957`. No change to Jank's tag layout or the website was needed for this test.

`probe.c` uses the real collector with C values encoded like `oref`: high tag `0xfffa`, low 48 bits of heap address. A tagged global points to a scanned heap object containing a tagged child. Finalizers detect premature collection **before dereferencing**. An unreachable third object must finalize as a positive control; after clearing the global, both formerly live objects must also finalize. A second chain tests a local live across `GC_gcollect`.

### Results (Emscripten 6.0.9, Node 24.18.0, `-m64 -O2`)

| Configuration | Observed |
| --- | --- |
| Upstream `b14ac78d` or Jank pin `327ef1f8` + upstream patch, pointer mask, explicit `GC_add_roots`, volatile local | Pass on both. Tagged global, heap edge and linear-memory stack slot retained their targets. Dropping the global allowed collection. |
| No global root registration (both builds) | Fail: all three finalizers ran with the global still live. The collector's Emscripten configuration sets `DATASTART == DATAEND`. |
| Registered global but collector compiled without `POINTER_MASK` (patched fork) | Fail: all three finalized. Root registration alone is insufficient. |
| Non-volatile local across collection (patched fork) | Global/heap tests passed, then both still-live local-chain objects finalized. Enabling the collector's `enable_emscripten_asyncify` option and linking with `-sASYNCIFY -sASYNCIFY_STACK_SIZE=128000` **also failed this test**, because of a 4-byte alignment mismatch ([below](#asyncify-local-scanning-on-wasm64)). |

### Repeat from an empty scratch directory

Set `P` to the absolute path of this directory's `probe.c`. Requires Git, Emscripten, CMake, Ninja and Node with memory64 support.

```sh
export EM_CACHE="$PWD/emcache"
git clone https://github.com/bdwgc/bdwgc upstream
git -C upstream checkout b14ac78d534dc38133788bed15cde6d4429c8809
git clone https://github.com/jank-lang/bdwgc.git gc
git -C gc checkout 327ef1f8c80a611b2f8b915850c8b2fd38e6595e
git -C upstream show --format= 3f4e077edb2496bfd14e625f3a440f38caac458a | git -C gc apply
src=gc # or upstream to test without backporting
emcmake cmake -G Ninja -S "$src" -B build \
  '-DCMAKE_C_FLAGS=-m64 -DPOINTER_MASK=0x0000FFFFFFFFFFFF' \
  -Denable_threads=OFF -DBUILD_SHARED_LIBS=OFF
cmake --build build --target gc
emcc -m64 -O2 -I"$src/include" "$P" build/libgc.a -sENVIRONMENT=node -o probe.cjs
node probe.cjs
```

To reproduce the negative controls, add `-DOMIT_ROOT_REGISTRATION` or `-DUNSPILLED_LOCAL` to the **probe** compilation, one at a time. For the mask control, use a fresh collector build with `-DCMAKE_C_FLAGS=-m64` and no other changes. Failures exit nonzero and report finalizer bits: `1` child, `2` parent, `4` unreachable control.

## Asyncify local scanning on wasm64

`emscripten_scan_registers` unwinds the wasm stack with Asyncify and passes the spilled locals to a callback as one linear-memory range. **Asyncify packs that range at 4-byte alignment, but BDWGC on wasm64 reads 8-byte words**, so it misses every pointer at an offset of 4 mod 8. BDWGC's own hook (`enable_emscripten_asyncify`: `scan_regs_cb` → `GC_push_all_stack` in `os_dep.c`) therefore misses about half of the live locals.

- In the probe above (`-DUNSPILLED_LOCAL`), all 14 tagged heap pointers in the range were at 4 mod 8, and the local chain was finalized while still live.
- [`asyncify-hook.c`](asyncify-hook.c) replaces the hook with `GC_set_push_other_roots`. It copies the range twice, the second copy shifted by 4 bytes, and scans both. With it, the local chain survives.
- **Trade-off:** the shifted scan also finds stale values, so the probe's strict positive control (an unreachable object must be finalized by the first collection) no longer holds. That object is retained conservatively. With only that check relaxed, the probe passes, including finalization after the global is dropped.

```sh
# collector configured with -Denable_emscripten_asyncify=ON
emcc -m64 -O2 -DUNSPILLED_LOCAL -sASYNCIFY -sASYNCIFY_STACK_SIZE=128000 -I"$src/include" \
  "$P" asyncify-hook.c build/libgc.a -sENVIRONMENT=node -o probe.cjs
```

The same mismatch broke the first attempt to run jank's flappy-bird example through its own blocking `-main` ([`MAIN=desktop`](../../../../jank-flappy-wasm/README.md#build-option-the-examples-own--main)): the game crashed with `not a number: nil` when play started. That build suspends `-main` inside `WindowShouldClose` with Asyncify. Collections run at that point or, for a stress test, right after `EndDrawing`, when the new game state is held only in `-main`'s locals. Results, collecting after every frame:

| Spilled-local roots | Result |
|---|---|
| none | crash (`not a number: nil`) as play starts, 5 of 5 runs. After each collection, 1–2 of the ~21 tagged pointers in the range point to unmarked objects. |
| the range as given (`GC_add_roots(begin, end)`, 8-byte scan) | same crash, 2 of 2 runs |
| two copies, one shifted by 4 bytes | the full game test passes, 3 of 3 runs, ~1,000 collections each |

Collecting only inside `WindowShouldClose`, which is what the shipped option does, the game also passed without any local roots (2 of 2 stress runs). At that point `-main` has just stored the state in `global-state`, so the shifted copies are a safeguard there; the `EndDrawing` point is what exposes the gap.

The copies must stay in memory. An earlier version wrote them to a static buffer that only the collector reads, and the game crashed the same way. Adding `asm volatile("" : : "r"(buf) : "memory")` after the copies fixed it, so `-O2` presumably deleted the stores (the generated code was not inspected).

This gives correct roots only at points where every live jank frame is suspended in an Asyncify-instrumented import. It is not the general case: a collection triggered by an allocation inside running jank code still can't see that code's wasm locals. JSPI provides no such range at all (see the [flappy-bird README](../../../../jank-flappy-wasm/README.md#garbage-collection-what-is-rooted-and-why-it-is-safe)).

**Allocation-time collection:** wrapping the `GC_malloc` family with the same Asyncify scan collects correctly *inside* running AOT `clojure.core` code (2/2 runs, 51 collections, peak heap 802 → 314 MiB), where plain BDWGC crashes 3/3. Limits: Asyncify alone costs ~1.7× runtime and ~2× wasm size, and stop-the-world pauses reached 333 ms. See the [probe](../../../../jank-flappy-wasm/probes/#collecting-inside-running-jank-code).

**Binaryen `--spill-pointers`** does the same without Asyncify once patched for wasm64 and lowered memory ([28-line patch](../../../../jank-flappy-wasm/probes/binaryen-spill-pointers-wasm64.patch)). Plain BDWGC then collected correctly inside `clojure.core` (9/9; without the pass 3/3 crash), at 3–10% runtime cost and 1.22 vs 0.92 MB gzipped wasm. The flappy-bird game passed 7/7 with collection inside `frame!` (`MAIN=spill`); without the pass it failed 4/4 at init. Limits: it over-retains (stale spill slots failed the integration release checks), it doesn't cover thrown values, and pauses are still full marks (up to 280 ms in the stress probe, 16.5 ms in the game). See the [probe](../../../../jank-flappy-wasm/probes/#binaryen---spill-pointers).

For a concrete workload that cannot wait for a frame boundary, and the choice between spilling, incremental marking and splitting the work into batches, see [**When one frame allocates too much to wait for a frame boundary**](long-frame-allocation.md).

**Incremental marking** on top of the spill build: default-VDB incremental (`GC_enable_incremental()`, every page dirty so no barriers needed) cuts the worst stopped pause on the game from ~10–15 ms to ~2.5 ms and is 20–30% faster overall on the stress probe. True explicit-dirty-bit incremental (`GC_set_manual_vdb_allowed(1)`) **corrupts jank during core load** — the runtime mutates pointers behind the marker with no write barriers — so that mode is blocked until barriers exist. See the [probe](../../../../jank-flappy-wasm/probes/#incremental-marking-what-works-what-doesnt).

Driving default-VDB slices **between frames without spill** also passed, including a collect-every-frame stress run, but did not improve the shipping build: the balanced configuration used 94.8 MB versus 52.6 MB and its maximum slice was 4.2–7.2 ms versus 4.3–5.3 ms for full collection. Naive slicing either finished whole cycles or never completed one. See the [configuration results](../../../../jank-flappy-wasm/probes/#between-frame-incremental-slices-without-spill).

## Which references need roots?

WasmGC traces engine-managed references; BDWGC scans registered linear memory. Neither treats an i64 in a WasmGC struct as an edge into the Jank heap. The [two-module Node probe](../../../../jank-flappy-wasm/probes/) uses real Jank C API values:

| Value carried in the engine-managed struct | Observed across collection |
|---|---|
| Immediate Jank integer | Five signed i32 inputs, including both endpoints, round-tripped after BDWGC collection and a requested engine GC. The tagged word is the value; no Jank allocation to retain. This does not cover boxed integers. |
| Token for a Jank string | The struct survived but the string and unreachable control both finalized. With the string also in a registered Jank slot, only the control finalized; after clearing the slot the string finalized too. |

Precision matters in the other direction: a *scanned linear-memory* slot holding a Jank integer equal to the string's address also retained the string in this test. BDWGC masks off the high bits distinguishing an immediate integer from a pointer. This is a constructed collision, not a measured game leak. [Lowering the browser memory index width](../../../../jank-flappy-wasm/README.md#browser-target-without-the-memory64-feature) doesn't change either heap's ownership rules.

## Can generated code protect a value during a call?

Yes, for the tested calls, without Asyncify. The [AOT integration probe](../integration/README.md) inserts an addressable, scoped root slot in a scratch copy of Jank's emitted C++. At `-O2 -flto`, the slot puts a tagged reference on the linear-memory C stack where BDWGC can see it. Compiler barriers keep the stores observable. Zeroing the slot at scope exit mattered to the release control in the argument test.

- **Arguments:** an argument rooted in its generated frame survived a native call that collected; the caller did not have to retain it. But an independent heap integer created by the native callee finalized prematurely unless the callee rooted it too.
- **Expression temporaries:** in `(first_arg (make_temp) (collect_next))`, the first operand is a newly boxed integer and the second triggers collection. With unchanged emitted code, **both** the temporary and unreachable control finalized inside that call. With a slot for the first operand, only the control finalized and the arity returned the correct integer.
- **Exceptional exit:** when the second operand collected and then threw a C++ sentinel, the same slot protected the temporary during collection. After the exception unwound past the generated frame and was caught, another collection finalized the temporary. This tested `-fexceptions` with a pointer-free exception, not the lifetime of a Jank object carried *by* an exception.

- **Thrown values:** C++ stores a thrown `object_ref` in `malloc`ed exception storage, which BDWGC does not scan. A value reachable only from an in-flight exception finalized during a collection in its `catch` or `finally` handler, both on wasm (`-fexceptions` and `-fwasm-exceptions`) and **in desktop jank**, where `e` then read a reused allocation in 5 of 5 runs. Registering each exception object as a root from `__cxa_allocate_exception` until `__cxa_free_exception` fixed every case tested (link-time wrap on wasm; `LD_PRELOAD` on desktop). See the [upstream draft](../../../../docs/upstream-issues/2026-12-03-jank-thrown-value-gc-root/). The flappy-bird example has no `try`/`throw`, so its own code does not hit this. Other runtime storage was audited by reading the source, not tested: closure contexts, boxes and `native_*` containers use BDWGC allocation (`new(UseGC)`/`gc_allocator`). `std::function` captures in `native_function_wrapper` use the default allocator; the one runtime use found (`loader::set_is_loaded`) captures by reference.

- **Native memory owned by GC objects:** BDWGC frees `make_box` objects without running their C++ destructors. On desktop jank, `ex-info` (stack trace), `re-pattern` (`std::regex`) and `re-matcher` (`std::string`) each leaked roughly 175, 920 and 370 bytes of `malloc` per object, while the GC heap stayed flat and a map control did not grow. A per-object destructor finalizer stopped the growth. The wasm64 game runtime leaks too (`re-pattern` ~670 B, `ex-info` ~32 B per call); the finalizer fixed both. See the [upstream draft](../../../../docs/upstream-issues/2026-12-03-jank-gc-objects-leak-native-memory/).

Reproduce the positive, negative and release controls with the integration directory's [`./run`](../integration/run). No production emitter was changed. A compiler pass would need to cover not only named bindings but already-evaluated operands that remain live while later operands run. Unknown native callees still need their own root discipline or a no-collection region. These are correctness checks, not pause measurements.

**Integration consequence:** backporting the configuration change gets a usable *allocator and collector for explicitly rooted references*, not a drop-in GC for arbitrary compiled Jank. A runtime port needs to register module/global storage and keep all live references visible across every possible collection (for example via compiler-maintained shadow root slots, or a separately validated Wasm-local scanning mechanism). Spilling just the witness local is not a general fix. The original C probe alone does not link libjank or validate typed allocation, compiled Jank frames, threads or browser behavior; the separate witnesses above test only the specified cases.
