// Does the wasm build leak malloc memory owned by collected jank objects?
// Calls the real AOT clojure.core ex-info / re-pattern through the C API and
// reports dlmalloc's in-use bytes and BDWGC's heap size after collections.
#include <jank/c_api.h>
#include <cpptrace/cpptrace.hpp>
#include <jank/runtime/obj/exception_info.hpp>
#include <jank/runtime/obj/re_pattern.hpp>
#include <gc/gc.h>
#include <malloc.h>
#include <cstdio>
#include <cstring>

extern "C" char __global_base, __heap_base;

extern "C" void jank_load_clojure_core();
extern "C" void jank_module_set_loaded(char const *);

// Workaround under test: run the C++ destructor when BDWGC frees the object.
template <typename T>
static jank_object_ref finalized(jank_object_ref o) {
  GC_register_finalizer_no_order(jank::runtime::detail::as_pointer(reinterpret_cast<jank::runtime::object *>(o)),
    [](void *p, void *) { static_cast<T *>(p)->~T(); }, nullptr, nullptr, nullptr);
  return o;
}

static double mib(size_t n) { return n / 1048576.0; }

int main(int argc, char const **argv) {
  GC_init();
  GC_add_roots(&__global_base, &__heap_base);
  GC_disable(); // wasm locals aren't scanned: collect only between batches
  return jank_init_static(argc, argv, true, [](int argc, char const **argv) {
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    char const *kind = argc > 1 ? argv[1] : "ex-info";
    bool const fin = argc > 2 && !std::strcmp(argv[2], "finalize");
    static jank_object_ref fn, map, msg, empty;
    if (!std::strcmp(kind, "ex-info")) fn = jank_deref(jank_var_intern_c("clojure.core", "ex-info"));
    else if (!std::strcmp(kind, "re-pattern")) fn = jank_deref(jank_var_intern_c("clojure.core", "re-pattern"));
    else fn = jank_deref(jank_var_intern_c("clojure.core", "hash-map")); // control
    msg = jank_string_create("a[0-9]+b+");
    empty = jank_deref(jank_var_intern_c("clojure.core", "hash-map"));
    for (int round = 1; round <= 4; ++round) {
      for (int i = 0; i < 20000; ++i) {
        if (!std::strcmp(kind, "ex-info")) {
          auto o = jank_call2(fn, msg, jank_call0(empty));
          if (fin) finalized<jank::runtime::obj::exception_info>(o);
        } else if (!std::strcmp(kind, "re-pattern")) {
          auto o = jank_call1(fn, msg);
          if (fin) finalized<jank::runtime::obj::re_pattern>(o);
        }
        else jank_call2(fn, msg, msg);
      }
      GC_enable();
      for (int n = 0; n < 4; ++n) { GC_gcollect(); GC_invoke_finalizers(); }
      GC_disable();
      std::printf("%s%s after %d: malloc MiB %.2f GC heap MiB %.2f\n", kind, fin ? " (finalized)" : "", round * 20000,
                  mib(mallinfo().uordblks), mib(GC_get_heap_size()));
    }
    return 0;
  });
}
