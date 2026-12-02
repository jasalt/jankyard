// C witness for Jank's oref tags; not libjank. Run optimized on memory64.
#include <gc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(sizeof(void *) == 8, "requires wasm64");
#define MASK UINT64_C(0x0000ffffffffffff)
#define TAG  UINT64_C(0xfffa000000000000)
static volatile uintptr_t root;
static unsigned finalized;
static void done(void *p, void *client) {
  (void)p;
  finalized |= (unsigned)(uintptr_t)client;
}
static __attribute__((noinline)) uintptr_t make(uintptr_t value, unsigned id) {
  uintptr_t *p = GC_malloc(sizeof *p);
  *p = value;
  GC_register_finalizer_no_order(p, done, (void *)(uintptr_t)id, NULL, NULL);
  return TAG | (uintptr_t)p;
}
static __attribute__((noinline)) uintptr_t chain(void) {
  return make(make(42, 1), 2);
}
static __attribute__((noinline)) void collect(void) {
  for (int i = 0; i < 12; ++i) {
    GC_gcollect();
    GC_invoke_finalizers();
  }
}
static int intact(uintptr_t r) {
  // Check finalization before decoding or dereferencing either pointer.
  if (finalized & 3) return 0;
  uintptr_t child = *(uintptr_t *)(r & MASK);
  return (child & ~MASK) == TAG && *(uintptr_t *)(child & MASK) == 42;
}
static __attribute__((noinline)) int stack_case(void) {
#ifdef UNSPILLED_LOCAL
  uintptr_t local = chain();
#else
  volatile uintptr_t local = chain(); // force a linear-memory stack slot
#endif
  collect();
  return intact(local);
}
int main(void) {
  GC_INIT();
  GC_set_finalize_on_demand(1);
#ifndef OMIT_ROOT_REGISTRATION
  GC_add_roots((void *)&root, (void *)(&root + 1));
#endif
  root = chain(); // tagged global -> scanned heap object -> tagged child
  make(0, 4);     // unreachable positive control for collection/finalization
  collect();
  if (!(finalized & 4) || !intact(root)) {
    fprintf(stderr, "global/heap check failed: finalizer bits=%u\n", finalized);
    return 1;
  }
  root = 0;
  collect();
  if (finalized != 7) { fprintf(stderr, "release: bits=%u\n", finalized); return 1; }
  finalized = 0;
  if (!stack_case()) { fprintf(stderr, "stack: bits=%u\n", finalized); return 1; }
  puts("tagged global, heap and linear-stack roots survived; dropped roots finalized");
  return 0;
}
