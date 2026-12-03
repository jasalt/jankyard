#pragma once
#include <cstdint>

// Probe lowering: take the slot address so it lives on the linear-memory C
// stack, not in an engine local. Keep its contents observable through scope exit.
struct stack_root {
  uintptr_t bits;
  explicit stack_root(void *ref) : bits(reinterpret_cast<uintptr_t>(ref)) {
    asm volatile("" : : "r"(&bits) : "memory");
  }
  ~stack_root() {
    asm volatile("" : : "r"(&bits) : "memory");
    bits = 0;
    asm volatile("" : : "r"(&bits) : "memory");
  }
};
