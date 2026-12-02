# Picture Plane / Vector Feedback

Native Jank reimplementation of [jasalt/vector-feedback](https://github.com/jasalt/vector-feedback/tree/a3df1a8191746cacb7b913f4a3b74d6f41f40dca), using the sibling [Slipstream port](../slipstream). Each 60 Hz simulation tick inserts a fresh rectangle and crosshair and projects every surviving frame through the current camera. Changing the camera bends the existing trail rather than replacing it with powers of a single transform.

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

## Renderer

`src/feedback/main.jank` constructs the source motif with `slipstream.core` paths, samples each contour once, then releases the paths. `feedback.model` retains row-major projective matrices, not images. `window.hpp` maps the cached motif through those matrices with `QTransform`, adds age- and time-tinted strokes and draws the HUD. The fixed aspect scale preserves the Y-up picture plane on resize. This is a Qt raster implementation, not a port of upstream's GLFW fragment shader: line coverage, overlapping colors and fonts can differ. No Jolt, Chez, browser or GPU context is required.
