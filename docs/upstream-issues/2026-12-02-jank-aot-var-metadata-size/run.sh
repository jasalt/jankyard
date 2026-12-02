#!/usr/bin/env bash
# Env: JANK (default: jank). Runs the module under the JIT, then as an AOT binary.
cd "$(dirname "$0")" || exit 1
JANK=${JANK:-jank}
echo "JIT:"
"$JANK" --module-path src run-main repro.main
echo "AOT:"
"$JANK" --module-path src compile repro.main --name repro && ./target/repro
