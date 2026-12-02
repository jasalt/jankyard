# Flappy Bird — Jank AOT + Raylib on wasm64

A browser port of [`raylib-jlt`’s Flappy Bird](https://github.com/jlt-commons/raylib-jlt/blob/7685ed987aa2dc27ab2499f2804bb28b793d6638/src/net/b12n/raylib_jlt/flappy_bird.clj), following the Jolt + Chez experiment `jolt-wasm-raylib` (EXP-017). Open [`index.html`](index.html) directly in a browser with **WebAssembly memory64** and WebGL: one self-contained file (~370 KiB), no server. SPACE or left click flaps; either restarts after a crash.

## What runs where

[`flappy_bird.jank`](flappy_bird.jank) contains the game: physics, pipe scrolling and recycling, scoring, collision, game-over/restart, input polling and all Raylib drawing. Host Jank compiles it ahead of time to C++, which Emscripten compiles to wasm64 together with Raylib’s web platform, a small subset of the Jank runtime and the [patched BDWGC](../vector-feedback/web/wasm/collector/README.md). [`main.cpp`](main.cpp) initializes the collector and hands Jank’s `frame` function to Emscripten’s browser loop. The shell page contains no game logic.

Unlike the Jolt version, there is no command buffer or C renderer. Jank calls `IsKeyPressed`, `DrawRectangle`, `DrawText` etc. directly through C++ interop, as the desktop example calls `rl/*`. Floating-point physics and `GetRandomValue` are kept, while Jolt needed integer tenths and its own LCG.

## Differences from the desktop example

- **Mutable native state.** The example’s immutable map is replaced by one static pointer-free struct ([`game.hpp`](game.hpp)). The tuning map is read by macros at compile time, so generated code uses no Vars, maps or boxed numbers and keeps no references in GC-visible storage. This avoids the [wasm root-visibility problem](../vector-feedback/web/wasm/integration/README.md), but it limits which Jank features can be used. The build fails if generated `init`/`frame` code depends on a Var or a heap literal.
- **No namespace loading.** The Wasm host calls the two generated functions directly. `clojure.core` and the general module loader are not included.
- **Browser frame owner.** Emscripten’s `requestAnimationFrame` loop replaces the blocking `loop`/`keep-running?` loop. The left-click flap and longer game-over text match the Jolt web port.
- **Raylib memory64 fix.** On wasm64, Emscripten passes `EM_JS` pointer arguments to JavaScript as BigInt values, but its `stringToUTF8` helper expects a Number address ([emscripten#16975](https://github.com/emscripten-core/emscripten/issues/16975), open). Raylib's `SetCanvasIdJs` (up to current `master`) therefore fails at startup. [`raylib-memory64.patch`](raylib-memory64.patch) converts the pointer with `Number(out)`. This is exact for every possible browser memory size, since addresses stay far below 2^53.

## Build and test

Requires host Jank `15a4be957` with matching source and installed headers, Emscripten 6.0.9, the memory64 BDWGC `libgc.a` built using the [collector instructions](../vector-feedback/web/wasm/collector/README.md), Python 3, curl, git, Node ≥ 22 and Chromium:

```sh
export JANK=/path/to/bin/jank INC=/path/to/lib/jank/0.1/include
export JANK_SRC=/path/to/jank-checkout GC_SRC=/path/to/patched-bdwgc
export GC_LIB=/path/to/wasm64-build/libgc.a EM_CACHE=/path/to/writable/emcache
./build                       # fetches and verifies the pinned Raylib on first run
node test.mjs /path/to/chromium
```

The test opens the generated `index.html` through `file://` in headless SwiftShader Chromium. It waits for the bird to fall to game over, restarts with a real mouse click, then sends Space key events until the bird passes two pipes. Real key and mouse events drive the game. JavaScript only reads the score and pipe positions to decide when to press Space, and never writes game state. `target/game-over.png` and `target/playing.png` are written for visual inspection. Verified with Chromium 153, twice in a row.
