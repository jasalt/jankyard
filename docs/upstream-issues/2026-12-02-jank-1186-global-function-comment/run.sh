#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
