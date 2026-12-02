#!/usr/bin/env bash
# Start the server, wait for it, run a 1-second eval, then show both what the
# eval's replies carried and what reached the server's own stderr.
# Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
rm -f .nrepl-port server.log
"$JANK" --module-path src run-main repro.core > server.log 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT
for _ in $(seq 1 240); do [[ -s .nrepl-port ]] && break; sleep 0.5; done
sleep 1
echo "--- replies to (do (cpp/usleep 1000000) :done):"
python3 client.py '(do (cpp/usleep 1000000) :done)'
sleep 1
echo "--- the server's own output:"
cat server.log
