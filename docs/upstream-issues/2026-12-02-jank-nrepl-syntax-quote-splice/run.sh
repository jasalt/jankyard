#!/usr/bin/env bash
# Start the server, then evaluate macro definitions over nREPL.
# Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
rm -f .nrepl-port server.log
"$JANK" --module-path src run-main repro.core > server.log 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT
for _ in $(seq 1 240); do [[ -s .nrepl-port ]] && break; sleep 0.5; done
sleep 1
eval_() { echo "--- $1"; python3 client.py "$1" | grep -v "^reply: {}$"; }
eval_ '(defmacro with-unquote [x] `(inc ~x))'
eval_ '(defmacro with-splice [& body] `(do ~@body))'
eval_ '(repro.core/in-file 1 2)'
eval_ '(eval (read-string "(defmacro via-eval [& body] `(do ~@body))"))'
eval_ '`(do ~@[1 2])'
