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

**Follow-up:** the [AOT integration witness](../integration/README.md) runs two actual Jank-generated arities with a registered module global and caller-side root slot, including negative controls for each.

**Host boundary:** a [two-module WasmGC/BDWGC probe](../../../../jank-flappy-wasm/probes/) checks both a missing host root and conservative retention by a tagged *integer*. The [lowered-memory browser build](../../../../jank-flappy-wasm/README.md#browser-target-without-the-memory64-feature) changes the memory index type, not these GC semantics.

**Integration consequence:** backporting the configuration change gets a usable *allocator and collector for explicitly rooted references*, not a drop-in GC for arbitrary compiled Jank. A runtime port needs to register module/global storage and keep all live references visible across every possible collection (for example via compiler-maintained shadow root slots, or a separately validated Wasm-local scanning mechanism). Spilling just the witness local is not a general fix. Typed allocation, optimized Jank-generated frames, threads, and browser behavior were not validated; this probe does not link libjank.
