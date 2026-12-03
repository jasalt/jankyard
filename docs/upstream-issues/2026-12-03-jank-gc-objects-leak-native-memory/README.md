# `ex-info`, `re-pattern` and `re-matcher` leak native memory: collected objects never run their destructors

Status: found 2026-12-03 while auditing jank's GC roots for the wasm port; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match on 2026-12-03 for "leak", "memory leak", "destructor", "finalizer", "regex memory", "re-pattern", "gc_cleanup". Related: [#41](https://github.com/jank-lang/jank/issues/41) (open: Boehm typed allocations).

Tested: jank `15a4be957` (Nix `jank-git`), x86_64 Linux, glibc 2.42. Each file runs with `jank --module-path . run-main <name>`.

---

## Issue draft

**Title:** `ex-info`, `re-pattern` and `re-matcher` leak native memory: collected objects never run their destructors

## Description

`make_box` allocates objects with `new(UseGC)`. BDWGC frees them without calling their C++ destructor. Some objects own memory outside the GC heap, and that memory is never freed:

| Object | Field | Owned memory |
|---|---|---|
| `exception_info` | `std::unique_ptr<cpptrace::raw_trace>` (always), `resolved_trace` | `malloc` |
| `re_pattern` | `std::regex` | `malloc` |
| `re_matcher` | `std::string match_input` | `malloc` (long inputs) |

Each object costs a fixed amount, so the leak grows with how many of these objects a program creates: e.g. a server building an `ex-info` per failed request, or a loop calling `re-pattern`.

## Reproduction

[`leak.jank`](leak.jank) creates 50,000 `ex-info`s per round, collects, and prints glibc `mallinfo2().uordblks` and `GC_get_heap_size`:

```clojure
(ns leak
  (:include "gc/gc.h" "malloc.h"))

(defn malloc-mib [] (/ (cpp/.-uordblks (cpp/mallinfo2)) 1048576.0))
(defn heap-mib [] (/ (cpp/GC_get_heap_size) 1048576.0))

(defn -main [& _]
  (doseq [round (range 4)]
    (dotimes [i 50000] (ex-info "boom" {:i i}))
    (dotimes [_ 4] (cpp/GC_gcollect))
    (println "after" (* 50000 (inc round)) "ex-info: malloc MiB" (malloc-mib) "GC heap MiB" (heap-mib))))
```

The other files change only the expression in the loop.

## Results

`malloc` MiB in use after each round (GC heap was flat at 13.4–13.5 MiB in every run):

| File | Expression | 50k | 100k | 150k | 200k | Growth per object |
|---|---|---:|---:|---:|---:|---:|
| [`ctrl.jank`](ctrl.jank) (control) | `(hash-map :msg "boom" :data {:i i})` | 59.9 | 60.3 | 60.3 | 60.3 | none |
| [`leak.jank`](leak.jank) | `(ex-info "boom" {:i i})` | 68.3 | 77.1 | 85.5 | 93.9 | ~175 B |
| [`repat.jank`](repat.jank) | `(re-pattern (str "a" i "b+"))` | 104.1 | 148.7 | 193.0 | 237.2 | ~920 B |
| [`rematch.jank`](rematch.jank) | `(re-matcher #"b+" (apply str (repeat 40 (str "abbb" i))))` | 77.8 | 96.0 | 113.8 | 131.7 | ~370 B |

One run each.

The AOT wasm64 build leaks too ([probe](../../../jank-flappy-wasm/probes/#native-memory-owned-by-collected-objects)): over 80,000 calls, `re-pattern` grew dlmalloc by ~670 B per call and `ex-info` by ~32 B (cpptrace has no unwinder there). The same finalizer kept both flat.

## Workaround

[`refin.jank`](refin.jank) registers a finalizer that runs the destructor when BDWGC frees the object:

```cpp
template <typename T>
inline jank::runtime::object_ref refin_finalized(jank::runtime::object_ref o) {
  GC_register_finalizer_no_order(jank::runtime::detail::as_pointer(o.raw()),
    [](void *p, void *) { static_cast<T *>(p)->~T(); }, nullptr, nullptr, nullptr);
  return o;
}
```

With both `re-pattern` and `ex-info` wrapped, `malloc` stayed at 63.6 MiB for all four rounds (200,000 of each).

## Possible fixes

1. In `make_box`, register a destructor finalizer for types that are not trivially destructible (or an opt-in `needs_finalizer` marker). This is `gc_cleanup`'s approach. Finalizers cost collector time and have ordering caveats.
2. Allocate the owned memory from the GC heap instead: `gc_allocator` for `std::basic_string`/`std::regex` internals, GC-allocated trace buffers. The regex internals may not accept an allocator.
3. For `exception_info`, capture the raw trace into a GC-allocated, pointer-free array of frame addresses instead of a `unique_ptr`.

Not checked: `future`/`promise`/`delay`/`atom` (mutexes, `folly::Synchronized`), whose destructors may also matter; Windows/macOS allocators.
