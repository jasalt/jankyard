#!/usr/bin/env bash
# Run both programs and print their exit statuses. Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
for f in repro exit workaround; do
  "$JANK" run "$f.jank"
  echo "$f.jank exit status: $?"
done
