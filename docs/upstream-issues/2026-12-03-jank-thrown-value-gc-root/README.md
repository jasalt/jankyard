# A caught value can be collected while its handler is still using it

Status: found 2026-12-03 while testing GC roots for jank on WebAssembly; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match on 2026-12-03 searching "exception gc", "thrown collected", "catch garbage", "__cxa_allocate_exception", the error text, and the `exception`/`GC` issue lists. Related: [#99](https://github.com/jank-lang/jank/issues/99) (open: value-based exception handling, which would remove this root gap), [#1029](https://github.com/jank-lang/jank/issues/1029) (open: `error_ref` in `exception_info`).

Tested: jank `15a4be957` (Nix `jank-git`, x86_64 Linux, libstdc++), plus the AOT wasm64 witness in [`../../../vector-feedback/web/wasm/integration/`](../../../vector-feedback/web/wasm/integration/README.md#thrown-values) (Emscripten 6.0.9; both `-fexceptions` and `-fwasm-exceptions`).

Run: `jank --module-path . run-main repro`. Workaround check: `c++ -shared -fPIC -O2 exception-roots-preload.cpp -o exroots.so -ldl`, then prefix the run with `LD_PRELOAD=$PWD/exroots.so`.

---

## Issue draft

**Title:** A caught value can be collected while its handler is still using it

## Description

`(throw x)` compiles to a C++ `throw` of an `object_ref`. The C++ runtime copies that `object_ref` into an exception object it allocates with `malloc` (`__cxa_allocate_exception`). BDWGC does not scan `malloc` memory. If the thrown value is reachable only through the exception, a collection during `catch` or `finally` can free it while the handler still uses it.

## Reproduction steps

[`repro.jank`](repro.jank):

```clojure
(ns repro
  (:include "gc/gc.h"))

(defn thrower [n] (throw (ex-info "boom" {:n n})))
;; Overwrite stale stack slots below the handler before collecting.
(defn deep [d] (if (zero? d) 0 (+ 1 (deep (dec d)))))

;; The thrown map is referenced only by the in-flight C++ exception object.
(defn caught-then-collect [n]
  (try
    (thrower n)
    (catch cpp/jank.runtime.object_ref e
      (deep 2000)
      (dotimes [_ 4] (cpp/GC_gcollect))
      (dotimes [i 200000] (vector i i))
      (:n (ex-data e)))))

(defn -main [& _]
  (println "expected 0..9:" (mapv caught-then-collect (range 10))))
```

## Expected

`expected 0..9: [0 1 2 3 4 5 6 7 8 9]`

## Actual

5 of 5 runs:

```
error: An object of type `exception_info` was expected here, but a `persistent_vector` was provided instead.
```

`e` now points into memory reused for one of the new vectors. The explicit `GC_gcollect` makes this deterministic. Ordinary allocation can trigger the same collection, but how often that happens in real programs was not measured. `(deep 0)` also failed in 3 of 3 runs, so the stack-overwrite is not required. When the function throws directly instead of via `thrower`, without `deep`, 2 of 2 runs printed the expected result. Conservative stack scanning probably keeps a stale copy alive there. This was not verified.

With `LD_PRELOAD` of [`exception-roots-preload.cpp`](exception-roots-preload.cpp), 5 of 5 runs printed the expected result.

[`fin.jank`](fin.jank) collects in a `finally` instead and reads `e` in an outer `catch` (`run-main fin`). It failed with the same error in 3 of 3 runs, and printed the expected result in 3 of 3 runs with the preload.

## Cause

- `codegen/cpp_processor.cpp` emits `throw static_cast<jank::runtime::object_ref>(…)` and `catch(jank::runtime::oref<jank::runtime::object> & e)`. `c_api.cpp` `jank_throw` also throws an `object_ref` by value.
- `catch (T &)` binds `e` to the object inside the exception allocation; there is no stack copy.
- libstdc++/libc++abi allocate that object with `malloc` (or an emergency pool). Both are outside BDWGC roots.
- A `finally` body runs inside `catch(...)` before `throw;` rethrows, so the in-flight value is equally unrooted there (`fin.jank`).

## Possible fixes

1. Register exception storage as roots for its lifetime. The preload workaround wraps `__cxa_allocate_exception`/`__cxa_free_exception` with `GC_add_roots`/`GC_remove_roots`. The same wraps fixed the wasm witness. A real version must be thread-safe. On Linux, `GC_add_roots` with threads is costly enough that a dedicated root table or a push-other-roots callback is likely better. Dependent exceptions (`std::rethrow_exception`) also need covering.
2. Throw a wrapper whose payload is GC-allocated **and** registered, e.g. a small `GC_MALLOC_UNCOLLECTABLE` cell freed by the wrapper destructor. The catch type changes accordingly.
3. Copy the payload into a scanned frame local at the start of every handler. `catch` would bind by value and immediately store to a local. Stack scanning then sees the copy. This covers handlers that jank emits, but not `finally` rethrow paths or C++ catches.
4. Value-based errors (#99) avoid C++ exception storage entirely.
