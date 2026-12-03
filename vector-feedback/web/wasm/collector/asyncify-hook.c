// Replacement for BDWGC's Emscripten Asyncify root hook (os_dep.c scan_regs_cb).
// Asyncify packs spilled wasm locals at 4-byte alignment; BDWGC reads 8-byte
// words, so on wasm64 it misses pointers at offsets = 4 mod 8. Scan two copies,
// the second shifted by 4 bytes, so every pointer lands on a word boundary.
#include <emscripten.h>
#include <gc.h>
#include <gc/gc_mark.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Alignas(8) char spill[2][64 << 10];

static void push_range(void *b, void *e) {
  size_t n = (char *)e - (char *)b;
  if (n + 4 > sizeof spill[0]) { fprintf(stderr, "spilled locals too large\n"); abort(); }
  memcpy(spill[0], b, n);
  memcpy(spill[1] + 4, b, n);
  GC_push_all_eager(spill[0], spill[0] + n);
  GC_push_all_eager(spill[1], spill[1] + n + 4);
}

static void push_locals(void) { emscripten_scan_registers(push_range); }

__attribute__((constructor)) static void install(void) { GC_set_push_other_roots(push_locals); }
