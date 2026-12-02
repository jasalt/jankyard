#!/usr/bin/env bash
# Env: JANK (default: jank). Runs the reproduction under a UTF-8 and the C locale.
cd "$(dirname "$0")" || exit 1
for lang in C.UTF-8 C; do
  env -u LC_ALL -u LC_CTYPE LANG=$lang "${JANK:-jank}" run repro.jank
  echo
done
