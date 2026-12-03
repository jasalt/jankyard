// Link with -Wl,--wrap=__cxa_allocate_exception,--wrap=__cxa_free_exception.
// libc++abi allocates exception objects with malloc, outside BDWGC's roots.
// Register each object for its lifetime, so a thrown oref is visible to
// collections in catch/finally handlers. Single-threaded probe.
#include <gc/gc.h>
#include <cstddef>
#include <cstdlib>

namespace {
  struct range { char *begin, *end; };
  range live[64];
}

extern "C" void *__real___cxa_allocate_exception(size_t) throw();
extern "C" void __real___cxa_free_exception(void *) throw();

extern "C" void *__wrap___cxa_allocate_exception(size_t size) throw() {
  auto *p = static_cast<char *>(__real___cxa_allocate_exception(size));
  for (auto &r : live) {
    if (!r.begin) {
      r = { p, p + size };
      GC_add_roots(r.begin, r.end);
      return p;
    }
  }
  std::abort(); // more than 64 exceptions in flight: out of probe slots
}

extern "C" void __wrap___cxa_free_exception(void *p) throw() {
  for (auto &r : live) {
    if (r.begin == p) {
      GC_remove_roots(r.begin, r.end);
      r = {};
      break;
    }
  }
  __real___cxa_free_exception(p);
}

extern "C" int exception_roots_live() {
  int n{};
  for (auto const &r : live) n += r.begin != nullptr;
  return n;
}
