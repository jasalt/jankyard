# qt-test

Minimal [jank](https://jank-lang.org) + Qt 6 Widgets app, compiled ahead of
time (AOT) into a native executable. It opens one `QLabel` window and exits when
the window is closed. Its main use is as a baseline for runtime memory use.
Sibling of [`../gtk-test`](../gtk-test).

```
src/qt_test/main.jank         the app (namespace qt-test.main, has -main)
build.sh                      AOT compile -> target/qt-test
run.sh                        run the built binary
measure.sh                    sample RSS/PSS/etc. of a running process
```

## Requirements

- jank with working AOT: `jank check-health` must report
  "jank can aot compile working binaries".
- Qt 6 Widgets development files and pkg-config. Tested with Qt 6.11.2
  (Fedora: `sudo dnf install qt6-qtbase-devel`).
- A display: Wayland/X11 session, Xvfb, or Qt's `offscreen` platform.

## Build

```sh
./build.sh                               # uses `jank` on PATH, -O2
JANK=/path/to/jank OPT=3 ./build.sh      # pick a jank and optimization level
```

`build.sh` takes the flags from `pkg-config --cflags --libs Qt6Widgets` and
splits `-I/path`, `-DNAME` and `-L/path` into the `-I /path` form jank expects.
It is the equivalent of:

```sh
jank -O2 -I /usr/include/qt6 -I /usr/include/qt6/QtWidgets ... \
     -D QT_WIDGETS_LIB ... -L /usr/lib64 -lQt6Widgets -lQt6Gui -lQt6Core \
     --module-path src compile qt-test.main --name qt-test
```

The first build creates a precompiled header (~10 s). The output is a single
~8.6 MB binary with the jank runtime linked in statically. Qt and the C/C++
runtime are linked dynamically.

### Nix-built jank on a non-Nix distro

This uses the same workaround as gtk-test. A Nix jank links against Nix
glibc/libstdc++, which are older than the system Qt needs. When `jank` resolves
into `/nix/store`, `build.sh` adds:

- `-Wl,--allow-shlib-undefined` to skip that link-time check
- `-Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2` to use the system loader.
  `/usr/lib64` is first in RUNPATH, so glibc, libstdc++ and Qt all come from the
  system.

These go in `JANK_EXTRA_FLAGS` with a leading space, because the Nix wrapper
joins them to its own flags with `:` and jank splits flags on spaces.

## Run

```sh
./run.sh
```

Headless:

```sh
QT_QPA_PLATFORM=offscreen ./run.sh                 # no display at all

Xvfb :99 -screen 0 1280x800x24 -nolisten tcp &     # or a virtual X server
DISPLAY=:99 QT_QPA_PLATFORM=xcb ./run.sh
```

## Measure memory

```sh
./measure.sh <label> <delay-seconds> -- <command...>
./measure.sh "jank qt" 2.5 -- ./run.sh
```

It starts the command, waits, prints RSS, PSS, private dirty, anonymous memory,
`[heap]`, peak RSS (HWM) and thread count from `/proc`, then kills the process.

### Baseline numbers

jank 0.1-alpha (git, Nix), `-O2`, Fedora 44, Qt 6.11.2, idle after 2.5 s,
3 runs (spread < 1 MB). The C++ reference is the same app written in C++
(`g++ -O2`).

| Variant                      | RSS   | PSS   | Private dirty | Threads |
|------------------------------|-------|-------|---------------|---------|
| C++ Qt, xcb (Xvfb)           | 34 MB | 28 MB | 4 MB          | 3       |
| **jank Qt, xcb (Xvfb)**      | 57 MB | 51 MB | 24 MB         | 10      |
| C++ Qt, offscreen            | 31 MB | 24 MB | 4 MB          | 1       |
| **jank Qt, offscreen**       | 53 MB | 47 MB | 24 MB         | 8       |

jank adds the same fixed **~23 MB** as in gtk-test: mostly the Boehm GC heap
filled while `clojure.core` loads, plus 7 GC marker threads.
`GC_MARKERS=1 GC_FREE_SPACE_DIVISOR=10` trims it by ~5 MB and 7 threads.

Qt Widgets paints in software (raster) whatever the platform, so these numbers
should be close to a real desktop session. A Wayland session uses the `wayland`
platform plugin instead of `xcb`, and a desktop platform theme plugin may load
too (not measured). For comparison, the GTK4 equivalent is ~115 MB RSS with the
cairo renderer (see `../gtk-test`).

## jank interop notes (as of this jank version)

- `cpp/new` allocates on the GC heap (`new (UseGC)`). That is unsafe for Qt
  objects: Qt frees children with a plain `delete`, and the GC can't see
  pointers stored inside Qt. Here `QApplication` and the `QLabel` are stack
  values bound in `let` inside `-main`. They live until `exec` returns, which is
  the usual Qt "hello world" layout. For widget trees, create the objects with
  plain `new` in a `cpp/raw` helper and let Qt's parent/child ownership manage
  them.
- `QApplication` holds references to `argc`/`argv` for its whole lifetime, so
  they are static variables in a `cpp/raw` block.
- Constructors use `(cpp/T. args...)`, members `(.method obj args...)`, statics
  `(cpp/T.method)`. Strings are passed as `(cpp/QString. "...")`.
