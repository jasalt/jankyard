# Single-threaded memory64 collector probe

**Candidate: BDWGC itself.** Upstream [3f4e077](https://github.com/bdwgc/bdwgc/commit/3f4e077edb2496bfd14e625f3a440f38caac458a) selects a 64-bit word size on wasm64. Its patch applies cleanly to the collector pinned by Jank `15a4be957`. No change to Jank's tag layout or the website was needed for this test.

`probe.c` uses the real collector with C values encoded like `oref`: high tag `0xfffa`, low 48 bits of heap address. A tagged global points to a scanned heap object containing a tagged child. Finalizers detect premature collection **before dereferencing**. An unreachable third object must finalize as a positive control; after clearing the global, both formerly live objects must also finalize. A second chain tests a local live across `GC_gcollect`.

### Results (Emscripten 6.0.9, Node 24.18.0, `-m64 -O2`)

| Configuration | Observed |
| --- | --- |
| Upstream `b14ac78d` or Jank pin `327ef1f8` + upstream patch, pointer mask, explicit `GC_add_roots`, volatile local | Pass on both. Tagged global, heap edge and linear-memory stack slot retained their targets. Dropping the global allowed collection. |
| No global root registration (both builds) | Fail: all three finalizers ran with the global still live. The collector's Emscripten configuration sets `DATASTART == DATAEND`. |
| Registered global but collector compiled without `POINTER_MASK` (patched fork) | Fail: all three finalized. Root registration alone is insufficient. |
| Non-volatile local across collection (patched fork) | Global/heap tests passed, then both still-live local-chain objects finalized. Enabling the collector's `enable_emscripten_asyncify` option and linking with `-sASYNCIFY -sASYNCIFY_STACK_SIZE=128000` **also failed this test**. We have not isolated why that configuration missed the local. |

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

**Follow-up:** the [AOT integration witness](../integration/README.md) runs two actual Jank-generated arities with a registered module global and caller-side root slot, including negative controls for each.

**Integration consequence:** backporting the configuration change gets a usable *allocator and collector for explicitly rooted references*, not a drop-in GC for arbitrary compiled Jank. A runtime port needs to register module/global storage and keep all live references visible across every possible collection (for example via compiler-maintained shadow root slots, or a separately validated Wasm-local scanning mechanism). Spilling just the witness local is not a general fix. Typed allocation, optimized Jank-generated frames, threads, and browser behavior were not validated; this probe does not link libjank.
