#!/usr/bin/env bash
# AOT-compile the app into target/qt-test.
# Env: JANK (jank executable, default: jank on PATH), OPT (optimization level, default: 2)
set -euo pipefail
cd "$(dirname "$0")"

JANK=${JANK:-jank}
OPT=${OPT:-2}

# pkg-config gives "-I/path -DNAME -lfoo"; jank wants them as separate args.
flags=()
for f in $(pkg-config --cflags --libs Qt6Widgets); do
  case $f in
    -I*|-D*|-L*) flags+=("${f:0:2}" "${f:2}") ;;
    -l*) flags+=("$f") ;;
  esac
done

# A Nix-built jank links against Nix glibc/libstdc++, which can be older than the
# ones the system Qt was built against. Skip that link-time check and use the
# system dynamic loader, so the binary runs on system glibc (-L /usr/lib64 below
# also puts /usr/lib64 first in RUNPATH). The leading space matters: the Nix
# wrapper joins JANK_EXTRA_FLAGS to its own flags with ':' while jank splits on spaces.
if [[ $(readlink -f "$(command -v "$JANK")") == /nix/store/* ]]; then
  export JANK_EXTRA_FLAGS=" -Wl,--allow-shlib-undefined -Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2${JANK_EXTRA_FLAGS:+ $JANK_EXTRA_FLAGS}"
fi

"$JANK" -O"$OPT" "${flags[@]}" -L /usr/lib64 \
  --module-path src \
  compile qt-test.main --name qt-test

echo "built target/qt-test"
