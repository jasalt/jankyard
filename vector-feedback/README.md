# Picture Plane / Vector Feedback

Native Jank reimplementation of [jasalt/vector-feedback](https://github.com/jasalt/vector-feedback/tree/a3df1a8191746cacb7b913f4a3b74d6f41f40dca), using the sibling [Slipstream port](../slipstream). Each 60 Hz simulation tick inserts a fresh rectangle and crosshair and projects every surviving frame through the current camera. Changing the camera bends the existing trail rather than replacing it with powers of a single transform.

**[Live WASM demo](https://jank-emscripten-vector-feedback.pages.dev/)**

Adapted to Jank from [earlier Jolt experiment](https://github.com/jasalt/vector-feedback).

## Run

**Fedora:** If `./run` reports `Qt6Widgets development files required`, install the development package and `pkg-config` in the same environment where you run the demo (host, toolbox, or VM). The Qt runtime alone does not provide `Qt6Widgets.pc`.

```sh
sudo dnf install qt6-qtbase-devel pkgconf-pkg-config
pkg-config --modversion Qt6Widgets   # should print a 6.x version
```

If the version check still fails in a Nix or custom shell, try `env -u PKG_CONFIG_LIBDIR /usr/bin/pkg-config --modversion Qt6Widgets` to check Fedora's default search path. If that works, run `./run` from a Fedora shell with `/usr/bin/pkg-config` on PATH and `PKG_CONFIG_LIBDIR` unset; set `JANK` to the compiler's absolute path if needed.

Then, from `jankyard/vector-feedback`:

```sh
git submodule update --init ../slipstream/vendor/SlugHorn
./run
```

Set `JANK=/path/to/jank` if it isn't on PATH. On x86-64 Fedora with Nix Jank and system Qt, `run` also needs `patchelf` for the local loader workaround. `SLIPSTREAM` overrides the default `../slipstream` source tree.

**Nix Jank + Fedora Qt:** From this directory in a Fedora shell, run:

```sh
sudo dnf install patchelf
export JANK="$(nix build ../../jank --no-link --print-out-paths)/bin/jank"
./run
```

**`patchelf: command not found`:** Install `patchelf` with `sudo dnf install patchelf` in the same Fedora environment where you launch the demo, then retry `./run`. Keep your existing `JANK` export; no rebuild is needed. Without `sudo`, supply `patchelf` just for this run:

```sh
nix shell nixpkgs#patchelf --command ./run
```

A startup error mentioning `getPollyPluginInfo` and `LLVM_23.1` can mean Nix Clang loaded Fedora's LLVM instead of its matching Nix build. The launcher refreshes `target/jank-sys` automatically, preferring Jank's own Clang/LLVM while using Fedora's loader and libc for Qt. To check the actual selection after running `./run`:

```sh
ldd target/jank-sys/bin/.jank-wrapped | grep -E 'lib(LLVM|clang-cpp|c\.so)'
```

Both compiler libraries should resolve under `/nix/store`. If not, retry `env -u LD_LIBRARY_PATH -u LD_PRELOAD ./run` to rule out shell overrides.

| Input | Effect |
| --- | --- |
| Left drag | Pan |
| Right drag | Yaw / pitch |
| Middle drag | Roll |
| Wheel | Dolly (zoom) |
| `+` / `-` | Grow / shrink the trail by 10 frames (8–78; initially 48) |
| Space / R | Pause or resume / reset |
| Escape | Close |

## Headless capture and tests

```sh
QT_QPA_PLATFORM=offscreen ./run --frames 48 --capture /tmp/feedback.ppm
./run-tests
```

`--frames N` renders exactly N fixed simulation steps instead of using wall time. `--capture` writes the final image in binary PPM format. The tests exercise the Jank model and check that actual offscreen rendering produces a growing trail (Python 3 required for the image check).

## Offline website

**[Live demo](https://jank-emscripten-vector-feedback.pages.dev/)** · Open **[`web/index.html`](web/index.html)** directly in a memory64/WebGL2-capable browser. The offline page runs AOT-compiled Jank simulation arities in wasm64 with a patched collector, and renders the picture plane as a Slipstream/Slug shape with WebGL2. See [`web/README.md`](web/README.md) for the runtime boundary, rebuild instructions and browser tests.

## FPS and benchmarking

The HUD counts **distinct frames painted by Qt** over wall-clock intervals of at least 0.5 s. `--` means there is not yet a sample. This is application paint FPS, not compositor scanout or the fixed 60 Hz simulation rate. The interactive loop sleeps only for the unused part of its 16.7 ms frame budget.

To measure uncapped throughput, run `QT_QPA_PLATFORM=offscreen ./run --frames 360`. The terminal reports 300 timed frames after 60 warm-up frames, excluding startup and capture-file I/O. At 1152×720 with the default 48-layer tail on a Ryzen 7 PRO 7840U, the previous Qt projective path stroker measured **41.3 FPS**; the batched line renderer measured **133.7–133.8 FPS** in two runs. Offscreen numbers show rendering headroom, not desktop presentation performance; use the live HUD on your display.

## Renderer

`src/feedback/main.jank` constructs the source motif with `slipstream.core` paths, samples each contour once, then releases the paths. `feedback.model` retains row-major projective matrices, not images. `window.hpp` projects the cached straight segments with `QTransform` and batches them into one device-space line draw per age. Segment positions retain perspective; stroke width approximates the projected scale at the motif center. This avoids applying Qt's general projective path stroker to every layer. The fixed aspect scale preserves the Y-up picture plane on resize. This is a Qt raster implementation, not a port of upstream's GLFW fragment shader: line coverage, overlapping colors and fonts can differ. No Jolt, Chez, browser or GPU context is required.

**Optional Slipstream GL path (`--gl`):** `window_gl.hpp` renders the same picture-plane shape through a real OpenGL 3.3 core context using upstream's Slug fragment shader (band indirection + curve texture coverage). The atlas, band/curve textures and mesh are built once at startup; the per-tail fragment hook is composed in Jank and compiled by the window. Each frame uploads the inverse-projected history matrices as `mat3` uniforms; the fragment shader evaluates analytic coverage for every surviving frame. This matches upstream's look exactly and offloads the tail to the GPU. Requires Qt6OpenGL and Qt6OpenGLWidgets development packages.
