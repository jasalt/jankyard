# Offline Jank AOT / WebGL2 demo

**[Live demo](https://jank-emscripten-vector-feedback.pages.dev/)**

Open `index.html` directly in a browser with **WebAssembly memory64 and WebGL2**. No server, npm, network requests or runtime installation. Drag to pan/tilt/roll, wheel to zoom, Space to pause, R to reset, +/- to resize history. The HUD reports rendered frames over wall time, not simulation ticks.

`aot/plane_model.jank` runs in the browser: host Jank emits C++ for its control and advance functions; Emscripten compiles those arities to wasm64. The browser-oriented Jank model uses native numeric interop rather than the desktop model’s maps/Vars; they are checked against each other, not claimed to be the same binary. WebGL2 draws the picture plane as a Slipstream/Slug shape, with band/curve textures exported at build time, and a fragment hook shades the feedback trail from the model’s history matrices. JavaScript instantiates the embedded module, handles browser input, schedules frames and submits draws. See [boundary.md](boundary.md).

This is the small-subset way to run jank on wasm. [`jank-flappy-wasm`](../../jank-flappy-wasm/) takes the other approach: the full runtime and `clojure.core`, running the game code of jank's flappy-bird example, compiled from its unmodified source file ([live demo](https://janky-bird-wasm.pages.dev)). The [repository README](../../README.md#wasm-demos) compares the two.

## Rebuild and test

From `vector-feedback`, with the host Jank executable and its matching source and packaged headers (tested `15a4be957`), Emscripten 6.0.9, Python 3 and the **patched collector** from the [collector build instructions](wasm/collector/README.md):

```sh
export JANK=/path/to/bin/jank INC=/path/to/lib/jank/0.1/include
export JANK_SRC=/path/to/jank-checkout GC_SRC=/path/to/patched-bdwgc
export GC_LIB=/path/to/wasm64-build/libgc.a EM_CACHE=/path/to/writable/emcache
web/build
node web/parity.mjs
node web/test.mjs /path/to/chromium
```

The build embeds Emscripten’s single-file module, the Slug asset and the generated shader hook in `index.html`. The parity test runs the same built module in Node, changes camera mid-trail, forces collection and checks all 432 coefficients against host `feedback.model`. The Chromium test opens the committed page via `file://` with SwiftShader and checks real rendering, pause, tail and reset. Neither test requires a dev server.

Runtime investigations: [memory64](wasm/memory64.md), [collector roots](wasm/collector/README.md) (including [Asyncify local scanning](wasm/collector/README.md#asyncify-local-scanning-on-wasm64)), [direct AOT arities](wasm/integration/README.md).
