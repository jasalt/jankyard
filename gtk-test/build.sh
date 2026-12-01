#!/usr/bin/env bash
# AOT-compile the app into target/gtk-test.
# Env: JANK (jank executable, default: jank on PATH), OPT (optimization level, default: 2)
set -euo pipefail
cd "$(dirname "$0")"

JANK=${JANK:-jank}
OPT=${OPT:-2}

# pkg-config gives "-I/path"; jank wants "-I /path". Same for "-l".
inc=$(pkg-config --cflags-only-I gtk4 | sed 's/-I/-I /g')
libs=$(pkg-config --libs-only-l gtk4)

# A Nix-built jank links against Nix glibc, which can be older than the glibc the
# system GTK was built against. Skip that link-time check and use the system
# dynamic loader, so the binary runs on system glibc (-L /usr/lib64 below also
# puts /usr/lib64 first in RUNPATH). The leading space matters: the Nix wrapper
# joins JANK_EXTRA_FLAGS to its own flags with ':' while jank splits on spaces.
if [[ $(readlink -f "$(command -v "$JANK")") == /nix/store/* ]]; then
  export JANK_EXTRA_FLAGS=" -Wl,--allow-shlib-undefined -Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2${JANK_EXTRA_FLAGS:+ $JANK_EXTRA_FLAGS}"
fi

# shellcheck disable=SC2086
"$JANK" -O"$OPT" $inc -L /usr/lib64 $libs \
  --module-path src \
  compile gtk-test.main --name gtk-test

echo "built target/gtk-test"
