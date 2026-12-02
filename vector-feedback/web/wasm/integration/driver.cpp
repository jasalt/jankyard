// bindings.hpp names actual symbols from the host Jank emitter.
#include "bindings.hpp"
#include <cstdio>
#include <cstring>

namespace rt = jank::runtime;
static rt::object_ref slot{_jank_null{}};
static unsigned finalized, safepoints;
static void done(void *, void *id) { finalized |= (uintptr_t)id; }
static void watch(rt::obj::integer_ref value, unsigned id) {
  GC_register_finalizer_no_order(value.operator->(), done, (void *)(uintptr_t)id, nullptr, nullptr);
}
extern "C" void force_collection() {
  ++safepoints;
  for(int n=0;n<12;++n) { GC_gcollect(); GC_invoke_finalizers(); }
}
__attribute__((noinline)) static void setup() {
  MODULE_CONSTANT = _jank_int(5000000042LL);
  watch(MODULE_CONSTANT, 1);
  auto value = _jank_int(5000000007LL);
  watch(value, 2);
  slot = value;
  watch(_jank_int(5000000000LL), 4); // unreachable control
}
__attribute__((noinline)) static bool check() {
  rt::object_ref dummy{_jank_null{}}; // unused implicit function parameter
  auto value = KEEP_LIVE(dummy, slot); // generated arity calls force_collection
  if(safepoints != 1 || finalized != 4) return false; // before dereferencing
  auto constant = MODULE_VALUE(dummy);
  auto integer_value = [](rt::object_ref v) {
    return static_cast<rt::obj::integer *>(rt::detail::as_pointer(v.raw()))->data;
  };
  return value.raw() == slot.raw() && integer_value(value) == 5000000007LL
      && integer_value(constant) == 5000000042LL;
}
int main(int argc, char **argv) {
  GC_INIT(); GC_set_finalize_on_demand(1);
  // Deliberately register exactly the module global used by module-value.
  if(argc == 1 || std::strcmp(argv[1], "omit-module") != 0)
    GC_add_roots(&MODULE_CONSTANT, &MODULE_CONSTANT + 1);
  if(argc == 1 || std::strcmp(argv[1], "omit-slot") != 0)
    GC_add_roots(&slot, &slot + 1);
  setup();
  if(!check()) { std::fprintf(stderr,"live check: finalized=%u safepoints=%u\n",finalized,safepoints); return 1; }
  slot = _jank_null{};
  MODULE_CONSTANT = _jank_null{};
  force_collection();
  if(finalized != 7) { std::fprintf(stderr,"release: finalized=%u\n",finalized); return 1; }
  std::puts("generated keep-live and module-value passed; released roots finalized");
}
