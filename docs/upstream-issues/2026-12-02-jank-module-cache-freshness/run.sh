#!/usr/bin/env bash
# The compiled-module cache (target/_cache): run-main never writes it, and a
# cached module stays in use after a header it includes changes.
# Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
run_jank() { "$JANK" -I src --module-path src "$@"; }
answer() { printf '#pragma once\ninline int answer() { return %s; }\n' "$1" > src/answer.hpp; }

rm -rf target
answer 1
echo "1. run-main: does it write the cache?"
run_jank run-main repro.core
echo "   object files in target/: $(find target -name '*.o' 2>/dev/null | wc -l)"

echo "2. compile-module, then run-main: the cached module is used"
run_jank compile-module repro.core > /dev/null
echo "   object files in target/: $(find target -name '*.o' 2>/dev/null | wc -l)"
run_jank run-main repro.core

echo "3. change only the header to return 2, then run-main"
sleep 1
answer 2
run_jank run-main repro.core
echo "   (expected 2: the cache entry predates answer.hpp)"

echo "4. touch the .jank source, then run-main: now the header change is seen"
sleep 1
touch src/repro/core.jank
run_jank run-main repro.core
