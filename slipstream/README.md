# Slipstream for Jank

An initial headless port of [Slipstream](https://github.com/jlt-commons/slipstream/tree/342231e77ae55fe373629cbcdf541c6255f3378e). Build a vector path, measure or stroke it, and pack named geometry into a [SlugHorn](https://github.com/AlphaPixel/SlugHorn) atlas. This is not yet a window renderer or a drop-in replacement for the Jolt library.

## Run

From `jankyard/slipstream`, with Git and a C++-interop-capable `jank` on PATH (tested with jank-0.1-alpha):

```sh
git submodule update --init vendor/SlugHorn
./run-tests                 # or JANK=/path/to/jank ./run-tests
jank -I vendor/SlugHorn --module-path src repl
```

Only the core SlugHorn sources are needed; no recursive submodules, system graphics libraries or display are required. The `shape` and `mesh` functions read built atlases and produce vertex data for renderers that cannot link SlugHorn (e.g. WebGL in a browser).

```clojure
(require '[slipstream.core :as path] '[slipstream.atlas :as atlas])

(atlas/with-atlas [a {:texture-width 512}]
  (path/with-path [p]
    (path/path-command! p [:rect 0 0 2 3])
    (println (path/arc-length p)) ; perimeter: 10
    (atlas/define-shape! a p :box))
  (atlas/build! a)
  (atlas/texture-info a :curve)) ; {:width ... :height ... :byte-count ...}
```

## Port boundary

* `slipstream.core` implements the upstream path command vocabulary, including transforms, `:add-path` and arcs, plus `sample`, `arc-length` and `stroke-path!`. Calls go directly to `slughorn::canvas::Path`; there is no opcode table at a native ABI, packed float buffer or Chez FFI shim.
* `slipstream.atlas` compiles SlugHorn's core implementation in its own namespace. `define-shape!` takes an atlas, a path and a keyword/string key. Its temporary C++ `Canvas` borrows the atlas for that call only. The path can be destroyed before `build!`. Curve precision can be 16 or 32; `texture-info` returns metadata and format, not borrowed texture memory. After `build!`, `shape` reads a shape's band and em metrics and `mesh` flattens explicit layers into upstream's 80-byte vertex layout (position, color, em coordinates, band transform, band location, effect id), skipping unknown keys as upstream does. Composite layer trees and named-key `add-shape!` are not ported: pass explicit layers to `mesh`.
* Use `with-path` and `with-atlas` for deterministic cleanup. For manual ownership use the matching namespace's `destroy!`; do not dereference or mutate the opaque resource cells. Resources are thread-confined.
* Not ported: general canvas painting, raw curve/texture byte access, composite layers, persistence, font/text, declarative scenes, Glimmer, GLFW and the demos. The mesh and shape data here can feed a renderer without bringing back the C ABI.

See `LICENSE` for Slipstream's license and `vendor/SlugHorn/LICENSE` for the native dependency's license.
