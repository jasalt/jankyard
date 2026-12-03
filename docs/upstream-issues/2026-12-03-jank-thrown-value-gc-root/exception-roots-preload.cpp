// Workaround: LD_PRELOAD into the jank binary. Registers each C++ exception
// object as a BDWGC root while it exists, so a thrown oref stays alive in
// catch/finally handlers. Single-threaded sketch, not production code.
#include <cstddef>
#include <cstdlib>
#include <dlfcn.h>

extern "C" void GC_add_roots(void *, void *);
extern "C" void GC_remove_roots(void *, void *);

namespace {
  struct range { char *begin, *end; };
  range live[64];
  template <typename F>
  F next(char const *name) { return reinterpret_cast<F>(dlsym(RTLD_NEXT, name)); }
}

extern "C" void *__cxa_allocate_exception(size_t size) noexcept {
  static auto real = next<void *(*)(size_t)>("__cxa_allocate_exception");
  auto *p = static_cast<char *>(real(size));
  for (auto &r : live) {
    if (!r.begin) {
      r = { p, p + size };
      GC_add_roots(r.begin, r.end);
      return p;
    }
  }
  std::abort();
}

extern "C" void __cxa_free_exception(void *p) noexcept {
  static auto real = next<void (*)(void *)>("__cxa_free_exception");
  for (auto &r : live) {
    if (r.begin == p) {
      GC_remove_roots(r.begin, r.end);
      r = {};
      break;
    }
  }
  real(p);
}
