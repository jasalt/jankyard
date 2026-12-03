# jankyard

Experiments with [jank](https://jank-lang.org): GUI apps, library ports and jank compiled to WebAssembly. Each directory has its own README.

| Directory | What it is |
|---|---|
| [`gtk-test/`](gtk-test/), [`qt-test/`](qt-test/) | Minimal AOT-compiled GTK4 and Qt 6 apps |
| [`glimmer/`](glimmer/), [`glimmer-qt/`](glimmer-qt/) | Port of glimmer and its Qt backend |
| [`slipstream/`](slipstream/) | Port of the Slipstream vector path / Slug atlas library |
| [`vector-feedback/`](vector-feedback/) | Picture Plane vector-feedback demo: native Qt, OpenGL and a wasm build |
| [`emscripten-flappybird/`](emscripten-flappybird/) | raylib-jlt's Flappy Bird ported to wasm |
| [`jank-flappy-wasm/`](jank-flappy-wasm/) | jank's own flappy-bird example on wasm |
| [`garbage-galaxy/`](garbage-galaxy/) | Design for a neon arcade survival game and interactive GC observatory |
| [`docs/`](docs/) | The C++/jank boundary and [upstream issue drafts](docs/upstream-issues/) |

## WASM demos

All three demos compile jank ahead of time on the host to C++, then build it with Emscripten for **wasm64** (WebAssembly memory64), linked against a [patched BDWGC](vector-feedback/web/wasm/collector/README.md). Jank's object references need 64-bit slots, but not necessarily a Memory64 browser: the default [jank-flappy-wasm build](jank-flappy-wasm/README.md#browser-target-without-the-memory64-feature) keeps those slots and emits 32-bit memory accesses. The [previous native Memory64 Flappy Bird page](https://github.com/jasalt/jankyard/blob/260996cb3b1ca9724954161f289172e6c7dbd10b/jank-flappy-wasm/index.html) is archived at [commit `260996c`](https://github.com/jasalt/jankyard/commit/260996cb3b1ca9724954161f289172e6c7dbd10b). The other two demos still require Memory64. None of them has a JIT, `eval` or a REPL in the browser. Each page is one Emscripten-built `index.html`. **Safari does not support [WebAssembly Memory64](https://caniuse.com/wf-wasm-memory64)**, and neither does any other iOS browser, since they all use Safari's engine.

| | Live | Page |
|---|---|---|
| [`vector-feedback/web/`](vector-feedback/web/) | [demo](https://jank-emscripten-vector-feedback.pages.dev/) | 141 KB |
| [`emscripten-flappybird/`](emscripten-flappybird/) | — | 370 KB |
| [`jank-flappy-wasm/`](jank-flappy-wasm/) | [demo](https://janky-bird-wasm.pages.dev) | 6.9 MB (1.49 MB gzipped) |

The demos use jank in two opposite ways.

**Small native subset** (`vector-feedback/web`, `emscripten-flappybird`). The jank code is written for the browser: its macros expand on the host into C++ interop that operates on one static, pointer-free struct. The generated functions use no Vars, persistent collections or boxed numbers, and the build fails if they start to. C++ calls those functions directly, and only a few runtime source files are linked in, without jank's startup, `clojure.core` or the module loader. The collector barely matters, because no state lives on the GC heap. The resulting pages are small and quick to build, but this isn't general jank: code that needs Vars, collections or non-trivial constants won't build this way. vector-feedback's browser model is therefore a separate program from the desktop `feedback.model`, and a test checks the two against each other.

**Full runtime** (`jank-flappy-wasm`). jank's own [flappy-bird example](https://github.com/jank-lang/jank/blob/15a4be957ebe655fd2ef1b9cc1c8221798c94fdd/example/gui/flappy-bird/src/org/jank_lang/example/flappy_bird.jank) is compiled from its byte-for-byte unmodified source file, and its game functions run as written: idiomatic jank with maps, vectors, `update-in`, destructuring and runtime `def`. About 126 runtime sources and all of `clojure.core`, compiled to C++, are linked in. Startup is the normal compiled-program path, which loads `clojure.core` and then the modules. State is persistent data in a Var, replaced each frame. Only `-main` is replaced: its blocking loop becomes a small driver, `web.jank`, that the browser calls once per frame. A [build option](jank-flappy-wasm/README.md#build-option-the-examples-own--main) runs the real `-main` instead, suspended each frame with Asyncify, for a page twice the size. The costs:
- **Garbage collection:** the collector can't see pointers held in Wasm locals, so it is disabled while jank runs and collects only between frames. The game allocates about 17 MiB/s; trimming Var metadata keeps pauses at 4–6 ms.
- **Size and build time:** a multi-megabyte page and a 3m40s clean build on 8 threads.

| | Small native subset | Full runtime |
|---|---|---|
| jank code | written for the web, macro-expanded to C++ interop | unmodified desktop source file; a browser driver replaces `-main` |
| Runtime linked | a few source files, no `clojure.core` | about 126 sources plus `clojure.core` |
| Startup | none; C++ calls generated functions | `clojure.core` and module loading |
| State | static pointer-free C++ struct | persistent jank data in a Var |
| Garbage collection | barely matters | static data registered as a root; collections only between frames |
| Clean build | short | 3m40s on 8 threads |

Inference, not tried: vector-feedback could run its real desktop `feedback.model` on the full-runtime setup, at the cost of a page measured in megabytes. Going the other way, idiomatic code such as the flappy-bird example can't use the subset approach without a rewrite.

Runtime notes: [memory64](vector-feedback/web/wasm/memory64.md), [collector roots](vector-feedback/web/wasm/collector/README.md) (including [Asyncify local scanning](vector-feedback/web/wasm/collector/README.md#asyncify-local-scanning-on-wasm64)), [direct AOT functions](vector-feedback/web/wasm/integration/README.md), and [Var metadata size](docs/upstream-issues/2026-12-02-jank-aot-var-metadata-size/) (upstream draft).
