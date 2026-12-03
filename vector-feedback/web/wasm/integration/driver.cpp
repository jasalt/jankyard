// bindings.hpp names actual symbols from the host Jank emitter.
#include "bindings.hpp"
#include "stack-root.hpp"
#include <cstdio>
#include <cstring>
#ifdef EXCEPTION_ROOTS
extern "C" int exception_roots_live();
#endif

namespace rt = jank::runtime;
static rt::object_ref slot{_jank_null{}};
static unsigned finalized, safepoints;
static bool test_native, root_native;
static void done(void *, void *id) { finalized |= (uintptr_t)id; }
static void watch(rt::obj::integer_ref value, unsigned id) {
  GC_register_finalizer_no_order(value.operator->(), done, (void *)(uintptr_t)id, nullptr, nullptr);
}
__attribute__((noinline)) static void collect() {
  for(int n=0;n<12;++n) { GC_gcollect(); GC_invoke_finalizers(); }
}
__attribute__((noinline)) static rt::object_ref native_value() {
  auto value = _jank_int(5000000011LL);
  watch(value, 8);
  return value;
}
extern "C" void force_collection() {
  ++safepoints;
  if (!test_native) { collect(); return; }
  auto local = native_value(); // not an argument or a field of the Jank caller
  stack_root root(root_native ? local.raw() : nullptr);
  collect();
  if (!(finalized & 8) && static_cast<rt::obj::integer *>(rt::detail::as_pointer(local.raw()))->data != 5000000011LL)
    std::abort();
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
// The first operand is still needed after evaluating the second. Its only
// intended root here is in the generated arity, not in this native helper.
static bool throw_next;
struct unwind_probe {};
__attribute__((noinline)) rt::object_ref make_temp() {
  auto value = _jank_int(5000000023LL);
  watch(value, 2);
  return value;
}
__attribute__((noinline)) int collect_next() {
  collect();
  if (throw_next) throw unwind_probe{};
  return 17;
}
rt::object_ref first_arg(rt::object_ref v, int n) {
  if (n != 17) std::abort();
  return v;
}
__attribute__((noinline)) static bool call_nested() {
  try {
    auto v = NESTED_VALUE(rt::object_ref{_jank_null{}});
    return !throw_next && finalized == 4 &&
      static_cast<rt::obj::integer *>(rt::detail::as_pointer(v.raw()))->data == 5000000023LL;
  } catch (unwind_probe const &) {
    return throw_next && finalized == 4;
  }
}
// A heap Jank value whose only reference is the C++ exception object, which
// Emscripten's libc++abi allocates with malloc: not a BDWGC root.
__attribute__((noinline)) void throw_heap() {
  auto value = _jank_int(5000000031LL);
  watch(value, 2);
  throw rt::object_ref{ value };
}
__attribute__((noinline)) void collect_now() { collect(); }
__attribute__((noinline)) static bool call_thrown(bool in_catch) {
  rt::object_ref const none{_jank_null{}};
  rt::object_ref v{_jank_null{}};
  try { v = in_catch ? CATCH_VALUE(none) : FINALLY_IN_FLIGHT(none); }
  catch (rt::object_ref const &e) { if (in_catch) return false; v = e; }
  return finalized == 4 && // checked before dereferencing
    static_cast<rt::obj::integer *>(rt::detail::as_pointer(v.raw()))->data == 5000000031LL;
}
int main(int argc, char **argv) {
  GC_INIT(); GC_set_finalize_on_demand(1);
  if (argc > 1 && (!std::strcmp(argv[1], "catch-value") || !std::strcmp(argv[1], "finally-in-flight"))) {
    watch(_jank_int(5000000000LL), 4);
    if (!call_thrown(!std::strcmp(argv[1], "catch-value"))) {
      std::fprintf(stderr, "thrown live check: finalized=%u\n", finalized);
      return 1;
    }
#ifdef EXCEPTION_ROOTS
    if (exception_roots_live() != 0) { std::fprintf(stderr, "exception root leaked\n"); return 1; }
#endif
    collect();
    if (finalized != 6) { std::fprintf(stderr, "thrown release: finalized=%u\n", finalized); return 1; }
    std::printf("%s: thrown value survived collection in handler; finalized after catch\n", argv[1]);
    return 0;
  }
  if (argc > 1 && std::strncmp(argv[1], "nested-", 7) == 0) {
    throw_next = std::strcmp(argv[1], "nested-throw") == 0;
    watch(_jank_int(5000000000LL), 4);
    if (!call_nested()) { std::fprintf(stderr, "nested live check: finalized=%u\n", finalized); return 1; }
    collect();
    if (finalized != 6) { std::fprintf(stderr, "nested release: finalized=%u\n", finalized); return 1; }
    std::printf("%s: only control finalized inside call; temporary finalized after exit\n", argv[1]);
    return 0;
  }
  test_native = argc > 1 && std::strncmp(argv[1], "native-", 7) == 0;
  root_native = test_native && std::strcmp(argv[1], "native-root") == 0;
  // Deliberately register exactly the module global used by module-value.
  if(argc == 1 || std::strcmp(argv[1], "omit-module") != 0)
    GC_add_roots(&MODULE_CONSTANT, &MODULE_CONSTANT + 1);
  if(!test_native && (argc == 1 || std::strcmp(argv[1], "omit-slot") != 0))
    GC_add_roots(&slot, &slot + 1);
  setup();
  if(!check()) { std::fprintf(stderr,"live check: finalized=%u safepoints=%u\n",finalized,safepoints); return 1; }
  slot = _jank_null{};
  MODULE_CONSTANT = _jank_null{};
  collect();
  if(finalized != (test_native ? 15u : 7u)) { std::fprintf(stderr,"release: finalized=%u\n",finalized); return 1; }
  std::puts("generated keep-live and module-value passed; released roots finalized");
}
