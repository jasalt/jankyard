// Collect at allocation time, i.e. in the middle of running jank code.
// Link with -sASYNCIFY and --wrap for the GC_malloc family. The collector stays
// disabled; when enough has been allocated, emscripten_scan_registers unwinds
// the stack (spilling wasm locals) and the collection scans that spill.
// wasm64 spill slots may be only 4-byte aligned while BDWGC scans in 8-byte
// steps, so copy the range twice, at offset 0 and +4 (see collector README).
#include <emscripten.h>
#include <gc/gc.h>
#include <gc/gc_typed.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifndef ALLOC_GC_THRESHOLD
  #define ALLOC_GC_THRESHOLD (16u << 20)
#endif

extern "C" {
void *__real_GC_malloc(size_t);
void *__real_GC_malloc_atomic(size_t);
void *__real_GC_malloc_explicitly_typed(size_t, GC_descr);
void *__real_GC_realloc(void *, size_t);
}

namespace {
  alignas(8) char spill[2][1 << 20];
  bool collecting, enabled;
  unsigned collections;
  double total_ms, max_ms;

  void collect_with_locals(void *begin, void *end) {
    auto const n{ static_cast<size_t>(static_cast<char *>(end) - static_cast<char *>(begin)) };
    if (n + 4 > sizeof(spill[0])) { std::fprintf(stderr, "spill too large: %zu\n", n); std::abort(); }
    std::memcpy(spill[0], begin, n);
    std::memcpy(spill[1] + 4, begin, n);
    asm volatile("" : : "r"(spill) : "memory");
    auto const t0{ emscripten_get_now() };
    GC_enable();
    GC_gcollect();
    GC_disable();
    auto const ms{ emscripten_get_now() - t0 };
    total_ms += ms;
    max_ms = ms > max_ms ? ms : max_ms;
    ++collections;
    std::memset(spill[0], 0, n);
    std::memset(spill[1] + 4, 0, n);
    asm volatile("" : : "r"(spill) : "memory");
  }

  void maybe_collect() {
    if (!enabled || collecting || GC_get_bytes_since_gc() < ALLOC_GC_THRESHOLD) return;
    collecting = true;
    emscripten_scan_registers(collect_with_locals);
    collecting = false;
  }
}

extern "C" {
void alloc_gc_enable() { enabled = true; }
unsigned alloc_gc_collections() { return collections; }
double alloc_gc_ms(int max) { return max ? max_ms : total_ms; }
void *__wrap_GC_malloc(size_t n) { maybe_collect(); return __real_GC_malloc(n); }
void *__wrap_GC_malloc_atomic(size_t n) { maybe_collect(); return __real_GC_malloc_atomic(n); }
void *__wrap_GC_malloc_explicitly_typed(size_t n, GC_descr d) {
  maybe_collect();
  return __real_GC_malloc_explicitly_typed(n, d);
}
void *__wrap_GC_realloc(void *p, size_t n) { maybe_collect(); return __real_GC_realloc(p, n); }
}
