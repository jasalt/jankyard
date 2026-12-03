# wasm64 AOT root integration probe

**Passed in Node 24.18.0** with host Jank `15a4be957`, Emscripten 6.0.9 and the [patched, single-threaded, pointer-masked collector](../collector/README.md). Two unchanged arity bodies emitted from `rooted.jank` run in a wasm64 executable with real Jank `object_ref`, heap integers, `_jank_int`, and BDWGC. No unresolved-import overrides or mock runtime functions are used.

`module-value` reads an emitted constant global. The driver registers that exact slot and initializes it using `_jank_int(5000000042)` as in the emitted loader. `keep-live` calls a native forced-collection hook and returns its argument. Its argument is a *different* boxed integer held across the call by a registered caller-side slot. This slot models a compiler-managed root; it is not automatically emitted. Neither integer fits Jank’s immediate integer encoding. The harness tests the generated return values, object identity for the argument, collection of an unreachable control, and finalization of both live objects after releasing the roots.

| Configuration | Finalizers after collection inside `keep-live` |
| --- | --- |
| Both roots registered | Control only (`4`); both return values correct. After release: all three (`7`). |
| Skip module registration | Control and module constant (`5`); expected failure before dereferencing. |
| Skip caller slot registration | Control and argument (`6`); expected failure before dereferencing. |

## Repeat

Build the patched fork and its `libgc.a` following the [collector instructions](../collector/README.md). Run this directory’s `./run` with absolute paths:

```sh
export JANK=/path/to/bin/jank INC=/path/to/lib/jank/0.1/include
export JANK_SRC=/path/to/jank-checkout GC_SRC=/path/to/patched-bdwgc
export GC_LIB=/path/to/wasm64-build/libgc.a EM_CACHE=/path/to/writable/emcache
./run
```

The script emits C++ from source, resolves compiler-generated names, compiles selected runtime source files for wasm64 and links with whole-program optimization to discard unused virtual methods. It checks both the success and the precise expected negative results; generated artifacts stay in the printed scratch directory.

**Boundary:** this calls the generated arities directly. It does **not** call `jank_load_rooted`, initialize `clojure.core`, bind Vars, or run the feedback application. The emitter already emits `GC_add_roots` in its normal loader; this experiment tests one actual module global, not the layout of all emitted root ranges. Full namespace loading is a separate runtime milestone.

## Can the generated frame own its roots?

`./run` now also builds a second executable. In a scratch copy of the emitted `keep-live`, it inserts `stack_root arg_root(x.raw())` before the native call. This models one codegen change; it is **not** a liveness analysis or a patch to the upstream compiler. [`stack-root.hpp`](stack-root.hpp) takes the slot's address and uses compiler barriers so `-O2 -flto` materializes the tagged word on the linear-memory C stack that BDWGC already scans. No Asyncify, explicit range registration for the stack slot, or caller root is needed. The module constant still has its own registered root.

| Scoped build, caller slot unregistered | While the native callee collects | After return and release |
|---|---|---|
| Generated frame roots argument | only unreachable control finalized (`4`); argument identity/value intact | `7` |
| Native callee also allocates and uses a separate integer, no native root | control **and still-live native integer** finalized (`12`); abort test before dereference | not tested |
| Both frames root their respective values | only control finalized (`4`); both values intact | `15` (all four objects) |

An earlier version kept the slot observable until scope exit but did **not** zero it. The release control then reported `5`, not `7`: the argument survived longer than intended in this optimized build. Clearing the slot on exit and keeping that store observable restored release in the probe. This does not guarantee prompt collection in a conservative heap.

**Limit:** spilling live arguments in emitted Jank is useful at declared safepoints but cannot protect independent temporaries in runtime/interop C++. Before collecting inside arbitrary calls, either instrument/audit those callees too or exclude collection there. These are forced collections in a single-threaded Node witness, not a game pause benchmark or an engine-managed Jank heap.
