# gtk-test

Minimal [jank](https://jank-lang.org) + GTK4 app, compiled ahead of time (AOT)
into a native executable. It opens one window with a label and exits when the
window is closed. Its main use is as a baseline for runtime memory use.

```
src/gtk_test/main.jank        the app (namespace gtk-test.main, has -main)
build.sh                      AOT compile -> target/gtk-test
run.sh                        run the built binary
measure.sh                    sample RSS/PSS/etc. of a running process
```

## Requirements

- jank with working AOT: `jank check-health` must report
  "jank can aot compile working binaries".
- GTK4 development files and pkg-config (Fedora: `sudo dnf install gtk4-devel`).
- A display: Wayland/X11 session, or headless Xvfb (see below).

## Build

```sh
./build.sh                               # uses `jank` on PATH, -O2
JANK=/path/to/jank OPT=3 ./build.sh      # pick a jank and optimization level
```

This is the equivalent of:

```sh
jank -O2 $(pkg-config --cflags-only-I gtk4 | sed 's/-I/-I /g') \
     -L /usr/lib64 $(pkg-config --libs-only-l gtk4) \
     --module-path src compile gtk-test.main --name gtk-test
```

The first build creates a precompiled header (~10 s). The output is a single
~8 MB binary with the jank runtime linked in statically. GTK and the C/C++
runtime are linked dynamically.

### Nix-built jank on a non-Nix distro

A jank from Nix links against Nix glibc. That can be older than the glibc the
system GTK was built against (here Nix glibc 2.42 vs Fedora 44 glibc 2.43), and
then the link fails with `undefined reference to ...@GLIBC_2.43`. When `jank`
resolves into `/nix/store`, `build.sh` adds:

- `-Wl,--allow-shlib-undefined` to skip that link-time check
- `-Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2` to use the system loader.
  `/usr/lib64` is first in RUNPATH, so glibc, libstdc++ and GTK all come from
  the system.

These go in `JANK_EXTRA_FLAGS` with a leading space, because the Nix wrapper
joins them to its own flags with `:` and jank splits flags on spaces.

## Run

```sh
./run.sh
```

Headless (no desktop session):

```sh
Xvfb :99 -screen 0 1280x800x24 -nolisten tcp &
DISPLAY=:99 GDK_BACKEND=x11 NO_AT_BRIDGE=1 ./run.sh
```

Useful GTK env vars: `GSK_RENDERER=cairo|ngl|vulkan` (force a renderer) and
`GSK_DEBUG=renderer` (print which renderer GTK picked).

## Measure memory

```sh
./measure.sh <label> <delay-seconds> -- <command...>
GSK_RENDERER=cairo ./measure.sh "jank gtk [cairo]" 2.5 -- ./run.sh
```

It starts the command, waits, prints RSS, PSS, private dirty, anonymous memory,
`[heap]`, peak RSS (HWM) and thread count from `/proc`, then kills the process.

### Baseline numbers

jank 0.1-alpha (git, Nix), `-O2`, Fedora 44, GTK 4.22.5, Xvfb, idle after 2.5 s:

| Variant                    | RSS    | PSS    | Private dirty | Threads |
|----------------------------|--------|--------|---------------|---------|
| jank hello, no GUI         | 28 MB  | 25 MB  | 24 MB         | 8       |
| C GTK4, cairo              | 92 MB  | 69 MB  | 22 MB         | 23      |
| **jank GTK4, cairo**       | 115 MB | 92 MB  | 42 MB         | 30      |
| C GTK4, default renderer   | 136 MB | 113 MB | 39 MB         | 43      |
| **jank GTK4, default**     | 159 MB | 136 MB | 59 MB         | 50      |

jank adds a fixed **~23 MB**: mostly the Boehm GC heap filled while
`clojure.core` loads (~16 MB), plus the binary itself and 7 GC marker threads.
`GC_MARKERS=1 GC_FREE_SPACE_DIVISOR=10` brings jank hello down to ~24 MB RSS
and 1 thread.

Under Xvfb, "default" probes GL/Vulkan, finds only software drivers and falls
back to cairo. On a real Wayland desktop with a GPU, the Vulkan renderer and
GPU driver load instead. Expect roughly 150–200 MB RSS there (not measured);
PSS is the fairer figure, since GTK libraries are shared with other apps.

## jank interop notes (as of this jank version)

- `GTK_WINDOW()` is a macro, and `cpp/unsafe-cast` rejects
  `GtkWidget*` -> `GtkWindow*`. A one-line `cpp/raw` inline helper does the cast.
- A `loop`/`recur` with no exit miscompiles under AOT
  (`'break' statement not in loop or switch statement`), so the main loop uses
  `while` with a real condition (GTK still has toplevel windows).
- jank string literals pass directly as `const char*` arguments.
