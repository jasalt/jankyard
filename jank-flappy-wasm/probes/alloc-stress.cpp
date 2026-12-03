// Long-running AOT clojure.core work whose live data is held only by wasm
// locals and the C stack, i.e. collections happen *inside* jank code.
// modes: off   - collector disabled (control: heap grows)
//        bdwgc - collector enabled, BDWGC collects on its own (no local scan)
//        async - disabled, alloc-gc.cpp collects via Asyncify at allocation
#include <jank/c_api.h>
#include <gc/gc.h>
#include <emscripten.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" char __global_base, __heap_base;
extern "C" void jank_load_clojure_core();
extern "C" void jank_module_set_loaded(char const *);
extern "C" unsigned alloc_gc_collections() __attribute__((weak));
extern "C" void alloc_gc_enable() __attribute__((weak));

// Pause timing for collections BDWGC starts on its own.
static double gc_t0, gc_total, gc_max;
static void on_gc(GC_EventType e) {
  if (e == GC_EVENT_START) gc_t0 = emscripten_get_now();
  else if (e == GC_EVENT_END) {
    auto const ms = emscripten_get_now() - gc_t0;
    gc_total += ms;
    gc_max = ms > gc_max ? ms : gc_max;
  }
}

static jank_object_ref core(char const *name) { return jank_deref(jank_var_intern_c("clojure.core", name)); }

int main(int argc, char const **argv) {
  GC_init();
  GC_add_roots(&__global_base, &__heap_base);
  GC_set_on_collection_event(on_gc);
  bool const enabled = argc > 1 && !std::strcmp(argv[1], "bdwgc");
  if (!enabled) GC_disable();
  if (argc > 1 && !std::strcmp(argv[1], "async")) {
    if (!alloc_gc_enable) { std::puts("async needs alloc-gc.cpp"); return 2; }
    alloc_gc_enable();
  }
  return jank_init_static(argc, argv, true, [](int argc, char const **argv) {
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    long const n = argc > 2 ? std::atol(argv[2]) : 200000;
    auto const t0 = emscripten_get_now();
    // (count (into #{} (map str (range n)))): a growing set of fresh strings,
    // referenced only from inside clojure.core's AOT frames while it runs.
    auto const set = jank_call2(core("into"), jank_call0(core("hash-set")),
      jank_call2(core("map"), core("str"), jank_call1(core("range"), jank_integer_create(n))));
    long const count = jank_to_integer(jank_call1(core("count"), set));
    // (reduce + (map count set)): reads every string back.
    long digits = jank_to_integer(jank_call3(core("reduce"), core("+"), jank_integer_create(0),
      jank_call2(core("map"), core("count"), set)));
    long expected = 0;
    for (long i = 0; i < n; ++i) expected += std::snprintf(nullptr, 0, "%ld", i);
    bool const ok = count == n && digits == expected;
    std::printf("%s n=%ld count=%ld digits=%ld/%ld %s; %.0f ms, heap %zu MiB, collections %u, gc total/max ms %.0f/%.1f\n",
                argc > 1 ? argv[1] : "off", n, count, digits, expected, ok ? "OK" : "WRONG",
                emscripten_get_now() - t0, GC_get_heap_size() >> 20,
                alloc_gc_collections ? alloc_gc_collections() : (unsigned)GC_get_gc_no(),
                gc_total, gc_max);
    return ok ? 0 : 1;
  });
}
