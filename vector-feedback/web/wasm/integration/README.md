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

**Boundary:** this calls the generated arities directly. It does **not** call `jank_load_rooted`, initialize `clojure.core`, bind Vars, or run the feedback application. The emitter already emits `GC_add_roots` in its normal loader; this experiment tests one actual module global, not the layout of all emitted root ranges. The next compiler-side experiment is to emit scoped root slots for values live across allocation/calls, then run `keep-live` without the caller providing its root. Full namespace loading is a separate runtime milestone.
