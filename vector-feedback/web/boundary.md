# Jank/Wasm boundary

## The two web implementations are not equivalent

The original Jolt Picture Plane browser build runs `feedback.model` and `feedback.visuals` in **Chez Scheme compiled to Wasm**. Its native C++ host uses the actual Slipstream/Slughorn effect renderer, uploads changing matrix uniforms, and draws through WebGL2. The large runtime/toolchain and cross-origin-isolated worker/shared-memory requirements are part of that implementation.

The Jank web page is a **static site with Jank at build time**:

| Component | Runs where | Reason |
| --- | --- | --- |
| `feedback.motif` + `slipstream.core` | Host Jank during `web/build` | Creates the same vector contour samples as the native app; the browser needs no Slughorn runtime. |
| `feedback.model` | Host Jank for native rendering and parity witnesses | Owns camera controls, timing and numerical history semantics. |
| `web/model.c` | Browser Wasm | Small freestanding numerical mirror of the Jank model, validated against Jank-generated history. |
| `webgl.js` + GLSL (optional `#webgl`) | Browser JS and graphics pipeline | Reads the same Wasm history; WebGL projects and clips line primitives from host-generated contours. No target libjank is involved. |
| `page.html.in` JavaScript | Browser | Browser events, DPR sizing, projective line projection/clipping, Canvas API calls and real FPS measurement. |
| HTML/CSS/UI strings | Static artifact | No Jank DOM or Glimmer web backend exists here. |

**Jank itself is not running in the browser.** The generated C++ from `jank compile-module --output-target cpp` still depends on libjank; it is not a portable freestanding Wasm module.

## Why not compile the Jank runtime?

A local probe generated C++ from `feedback.model`, but `jank::runtime::detail::is_tagged_small_real` casts `void *` to `u64` with `std::bit_cast`. On `wasm32`, that is a four-byte source versus an eight-byte destination and Clang rejects it. Jank's NaN-boxed object representation is designed around 64-bit pointers. A general port must solve that representation throughout the runtime and emitter, not add a compiler flag.

It must also provide a compatible target libjank and dependencies, including a replacement for BDWGC or a WasmGC-backed implementation. Emscripten or Zig can provide a C/C++ cross toolchain; neither supplies those Jank runtime semantics. The native Qt renderer would additionally need a separate Wasm Qt build. Those efforts are outside this demo's working boundary.

## How to keep new work mainly in Jank

1. **Prefer host-side computation and immutable assets.** Geometry sampling, precomputed lookup tables and model witnesses belong in Jank when they can be produced during `web/build`.
2. **Keep simulation semantics in `feedback.model`.** Optimizations should first be implemented and measured there. The packed matrix ring is an example: Jank performs the same numerical updates without rebuilding vectors.
3. **Keep the browser mirror narrow and numerical.** `web/model.c` has no allocator, WASI, exceptions, GC, FFI or DOM access. It exports a matrix buffer and a small set of controls. Changes to camera formulas or controls must be followed by `web/parity.mjs`.
4. **Keep unavoidable browser APIs in JavaScript.** Canvas 2D is not C++ or Jank. Calling it through a C wrapper would still lower to JavaScript and add an adapter rather than eliminate the boundary.
5. **Do not introduce a second general-purpose interpreter.** Translating an ad-hoc Jank subset to JavaScript, or embedding another Scheme interpreter, would obscure the runtime boundary and add maintenance without establishing Jank-to-Wasm support.

A future restricted Jank-to-Wasm compiler could generate `model.c` or its Wasm equivalent from typed numeric Jank functions. That would make Jank authoritative at the source/code-generation level, but it is a compiler project, not something the current pipeline performs. A future full WasmGC Jank runtime would enable a different design; neither is claimed here.

## Native mutability contract

`feedback.model/initial` creates a fresh private 78x9 double buffer. `advance!` mutates that history in place; it is deliberately not a persistent-state update. Do not retain a state and expect its history to remain unchanged after it is advanced elsewhere. Use `(history state)` for a value snapshot. Reset creates a fresh buffer; camera controls remain value-based and pause does not mutate the history.

The browser uses the same fixed-capacity layout. `tail` controls only logical depth, never the physical ring capacity. This is important when shrinking from 48 to 38 while the write head has wrapped.

## Validation boundary

`web/parity.mjs` checks all 432 values after a fixed-camera phase, a mid-run camera change and additional wraparound. `test/model.jank` independently checks the original recurrence, ring wraparound, identity replacement and shrinking history. `web/test.mjs` checks real browser canvas output and controls. These tests validate this particular numerical mirror and UI, not arbitrary Jank execution, GPU equivalence with Jolt, or every control timing/device combination.
