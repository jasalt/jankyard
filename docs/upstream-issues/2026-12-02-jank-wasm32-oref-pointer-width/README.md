# wasm32 porting question: does `oref` require 64-bit pointers?

Status: investigated 2026-12-02; not reported yet.  
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).  
Duplicate check: searched open and closed issues for `wasm32`, `wasm`, `WebAssembly`, `emscripten`, and `bit_cast`; found no ticket specifically about this cast on wasm32.

---

## Issue draft

**Title:** wasm32 porting question: is there a planned representation for `oref` on 32-bit pointer targets?

We’re exploring whether a browser can run a small AOT-compiled Jank simulation. Host Jank can emit C++ for the module, but the result still uses libjank. Before trying to cross-build the runtime, we wanted to check whether 64-bit pointers are an intentional target requirement.

In [`jank::runtime::detail::is_tagged_small_real` at `15a4be957`](https://github.com/jank-lang/jank/blob/15a4be957/compiler%2Bruntime/include/cpp/jank/runtime/oref.hpp#L113-L117), `std::bit_cast<u64>(val)` takes a `void*` as its source. `bit_cast` requires equal source and destination sizes. On wasm32 those are four and eight bytes respectively.

### Minimal reproduction

This isolates the operation using Clang’s `bit_cast` intrinsic, so no target C++ sysroot, Jank build, or browser is needed. Tested with Clang 21.1.8 on x86_64 Linux:

```sh
probe='unsigned long long bits(void *p) { return __builtin_bit_cast(unsigned long long, p); }'
printf '%s\n' "$probe" | clang++ --target=wasm32 -std=c++20 -x c++ -fsyntax-only -
# Control: same expression with an eight-byte pointer
printf '%s\n' "$probe" | clang++ --target=wasm64 -std=c++20 -x c++ -fsyntax-only -
```

**Observed:** wasm32 reports `size of '__builtin_bit_cast' source type 'void *' does not match destination type 'unsigned long long' (4 vs 8 bytes)`. The wasm64 syntax check succeeds. This is a reduced ABI probe, not a full build with Emscripten or Zig, nor evidence that a wasm64 runtime or collector works.

### Question for maintainers

Is the current runtime intentionally 64-bit-pointer-only? If so, would an explicit target-width diagnostic or a note in the supported-target documentation be welcome? If wasm32 is a target of interest, is there an existing design or tracking issue for the value representation and GC handling that we should follow?

We’re not proposing a wider integer cast as a fix: `oref` also carries inline doubles and high-bit tags, and the collector needs to recognize tagged heap references. Changing the comparison alone would not give a four-byte slot those semantics.
