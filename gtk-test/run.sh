#!/usr/bin/env bash
# Run the AOT binary. Extra args are passed through.
set -euo pipefail
cd "$(dirname "$0")"

bin=target/gtk-test
[[ -x $bin ]] || { echo "missing $bin, run ./build.sh first" >&2; exit 1; }

exec "$bin" "$@"
