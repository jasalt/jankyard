#!/usr/bin/env bash
# AOT-compile an example into target/<name>.
#   ./build.sh counter        (namespace glimmer-qt.counter, in examples/ or test/)
# Env: JANK (jank executable, default: jank on PATH), OPT (default: 2),
#      GLIMMER (glimmer checkout, default: ../glimmer)
set -euo pipefail
cd "$(dirname "$0")"

name=${1:?usage: ./build.sh <example>}
JANK=${JANK:-jank}
OPT=${OPT:-2}
GLIMMER=${GLIMMER:-../glimmer}

# pkg-config gives "-I/path -DNAME -lfoo"; jank wants them as separate args.
flags=()
for f in $(pkg-config --cflags --libs Qt6Widgets); do
  case $f in
    -I*|-D*|-L*) flags+=("${f:0:2}" "${f:2}") ;;
    -l*) flags+=("$f") ;;
  esac
done

# A Nix-built jank runs on Nix glibc, older than the one the system Qt needs.
# Two consequences, both handled here:
#  - jank compile loads each module into its own JIT, which must dlopen Qt. So
#    the compiler runs from a copy patched to use the system loader, with
#    /usr/lib64 first in its RUNPATH (an env var would leak into the Nix clang it
#    spawns). It sits next to a `lib` link so it still finds its resources.
#  - The output binary links with the Nix toolchain: skip the link-time glibc
#    version check and use the system dynamic loader (-L /usr/lib64 below also
#    puts it first in RUNPATH). The leading space matters: the Nix wrapper joins
#    JANK_EXTRA_FLAGS to its own with ':' while jank splits on spaces.
jank_real=$(readlink -f "$(command -v "$JANK")")
if [[ $jank_real == /nix/store/* ]]; then
  nix_bin=$(dirname "$jank_real")
  sys=$PWD/target/jank-sys
  if [[ ! -x $sys/bin/.jank-wrapped || $sys/bin/.jank-wrapped -ot $nix_bin/.jank-wrapped ]]; then
    mkdir -p "$sys/bin"
    install -m 755 "$nix_bin/.jank-wrapped" "$sys/bin/.jank-wrapped"
    rpath=$(patchelf --print-rpath "$sys/bin/.jank-wrapped")
    patchelf --set-interpreter /lib64/ld-linux-x86-64.so.2 \
             --set-rpath "/usr/lib64:$rpath" "$sys/bin/.jank-wrapped"
    ln -sfn "$(dirname "$nix_bin")/lib" "$sys/lib"
    { sed '$d' "$nix_bin/jank"
      echo "exec \"$sys/bin/.jank-wrapped\" \"\$@\""; } > "$sys/bin/jank"
    chmod +x "$sys/bin/jank"
  fi
  JANK=$sys/bin/jank
  export JANK_EXTRA_FLAGS=" -Wl,--allow-shlib-undefined -Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2${JANK_EXTRA_FLAGS:+ $JANK_EXTRA_FLAGS}"
fi

# jank caches each compiled module by its .jank source, so a change to a header
# it includes would go unnoticed: drop the cache when a header is newer.
if [[ -d target/_cache && -n $(find src -name '*.hpp' -newer target/_cache) ]]; then
  rm -rf target/_cache
fi

"$JANK" -O"$OPT" "${flags[@]}" -I src -L /usr/lib64 \
  --module-path "$GLIMMER/src:src:examples:test" \
  compile "glimmer-qt.$name" --name "$name"

echo "built target/$name"
