// Real jank C ABI. JavaScript drives each step in a separate call, so no
// suspended C++ frame accidentally owns the string during collection.
#include <jank/c_api.h>
#include <gc/gc.h>
#include <emscripten.h>
#include <cstdint>
#include <cstdlib>

extern "C" char __global_base, __heap_base;
static volatile jank_object_ref slot;
static int finalized;
static void done(void *, void *) { ++finalized; }

int main(int argc, char const **argv) {
  GC_init();
  GC_add_roots(&__global_base, &__heap_base);
  GC_disable();
  return jank_init_static(argc, argv, true, [](int, char const **) { return 0; });
}

extern "C" {
EMSCRIPTEN_KEEPALIVE uint64_t make(int retain) {
  auto value = jank_string_create("host-owned Jank string");
  auto bits = reinterpret_cast<uintptr_t>(value);
  if ((bits >> 48) != 0xfffa) std::abort();
  GC_register_finalizer_no_order(reinterpret_cast<void *>(bits & 0x0000ffffffffffffULL),
                                 done, nullptr, nullptr, nullptr);
  if (retain == 1) slot = value;
  if (retain == 2) { // A Jank *integer*, not a reference to the string.
    slot = jank_integer_create(bits & 0x0000ffffffffffffULL);
    if ((reinterpret_cast<uintptr_t>(slot) >> 48) != 0xfff9) std::abort();
  }
  return bits; // i64, not an Emscripten JS pointer conversion
}
EMSCRIPTEN_KEEPALIVE int matches(uint64_t bits) {
  return reinterpret_cast<uintptr_t>(slot) == bits &&
         jank_equal(slot, jank_string_create("host-owned Jank string"));
}
EMSCRIPTEN_KEEPALIVE void release() { slot = nullptr; }
EMSCRIPTEN_KEEPALIVE int collect() {
  GC_enable();
  for (int i = 0; i < 4; ++i) { GC_gcollect(); GC_invoke_finalizers(); }
  GC_disable();
  return finalized;
}
}
