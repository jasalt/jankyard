# Over nREPL, a `defmacro` whose syntax-quote uses `~@` fails: "`clojure.core/concat*` is private"

Status: found 2026-12-02 while live-editing jank-time-tracker over nREPL; not
reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#317](https://github.com/jank-lang/jank/issues/317) (private `clojure.core` vars referred into all namespaces).

Local context: sending all of `src/jktt/qt.jank` to the running app fails on its
`failure` macro, so only the changed forms can be sent.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`. `client.py` needs `python3`.

---

## Issue draft

**Title:** Over nREPL, a `defmacro` whose syntax-quote uses `~@` fails: "`clojure.core/concat*` is private"

## Description

Evaluated over nREPL, a `defmacro` whose body syntax-quotes with
unquote-splicing (`~@`) fails to analyze: the expansion refers to the private
`clojure.core/concat*`. The same `defmacro` works everywhere else I tried: in
a loaded file, through `eval` (also when that `eval` runs inside an nREPL
eval), and with `~` instead of `~@`. A bare syntax-quote with `~@` also
evaluates fine over nREPL. So it looks specific to how the nREPL server
evaluates a `defmacro` form.

This hits the usual workflow of sending a buffer or file to the REPL as soon
as it contains such a macro.

## Reproduction steps

`src/repro/core.jank`:

```clojure
(ns repro.core
  "An nREPL server, kept up for a minute."
  (:require [jank.nrepl.server.core :as nrepl])
  (:include "unistd.h"))

(defmacro in-file
  "A macro with ~@, defined in a loaded file: works."
  [& body]
  `(do ~@body))

(defn -main [& _]
  (when-let [err @(nrepl/background-main)]
    (throw err))
  (cpp/usleep 60000000))
```

`run.sh`:

```sh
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
```

`client.py` (a minimal nREPL client, standard library only) sends one eval
and prints the replies; it's in this directory.

Actual:

```text
--- (defmacro with-unquote [x] `(inc ~x))
reply: {'value': "#'user/with-unquote"}
reply: {'status': ['done']}
--- (defmacro with-splice [& body] `(do ~@body))
reply: {'err': '─ analyze/private-var ──────────────────────────────────────────────────────────\nerror: The var `clojure.core/concat*` is private and can only be accessed from namespace `clojure.core`.\n...'}
reply: {'status': ['done', 'eval-error']}
--- (repro.core/in-file 1 2)
reply: {'value': '2'}
reply: {'status': ['done']}
--- (eval (read-string "(defmacro via-eval [& body] `(do ~@body))"))
reply: {'value': "#'user/via-eval"}
reply: {'status': ['done']}
--- `(do ~@[1 2])
reply: {'value': '(do 1 2)'}
reply: {'status': ['done']}
```

Expected: `(defmacro with-splice ...)` evaluates to `#'user/with-splice`, as
the same form does through `eval`.

## jank health check

jank built by Nix from `main` at
[`15a4be9`](https://github.com/jank-lang/jank/commit/15a4be957ebe655fd2ef1b9cc1c8221798c94fdd)
(2026-11-27), clang and LLVM 23.1.0.

```text
─ system ───────────────────────────────────────────────────────────────────────
─ ✅ operating system: linux
─ ✅ default triple: x86_64-unknown-linux-gnu

─ jank install ─────────────────────────────────────────────────────────────────
─ ✅ jank version: jank-0.1-alpha
─ ✅ jank cmake build type: Release
─ ✅ jank resource dir: /nix/store/hm5i5irvlvxb81n32wfzn53k9n6hhgfh-jank-git/bin/../lib/jank/0.1 
─ ✅ jank resolved resource dir: /nix/store/hm5i5irvlvxb81n32wfzn53k9n6hhgfh-jank-git/bin/../lib/jank/0.1 (found)
─ ✅ jank user cache dir: /home/user.guest/.cache/jank/x86_64-unknown-linux-gnu-a7478056bbc15121eaa62667fdd8978b22b93f52b4ad7e78236b1d1250336947 (found)

─ clang install ────────────────────────────────────────────────────────────────
─ ✅ configured clang path: /nix/store/zc59v8j8rz75vkg4dispqcrh50d0lf97-clang-wrapper-23.1.0/bin/clang++ (found)
─ ✅ configured clang resource dir: /nix/store/zc59v8j8rz75vkg4dispqcrh50d0lf97-clang-wrapper-23.1.0/resource-root (found)

─ jank runtime ─────────────────────────────────────────────────────────────────
─ ✅ jank runtime initialized
─ ✅ jank pch path: /home/user.guest/.cache/jank/x86_64-unknown-linux-gnu-a7478056bbc15121eaa62667fdd8978b22b93f52b4ad7e78236b1d1250336947 (found)
─ ✅ jank can jit compile c++
─ ✅ jank can aot compile working binaries
```

## Machine information

```text
Linux lima-default 6.19.10-300.fc44.x86_64 #1 SMP PREEMPT_DYNAMIC Wed Mar 25 18:23:49 UTC 2026 x86_64 GNU/Linux
```

## Additional context

The same happens after `(in-ns 'some.ns)` in the same session, so it isn't
about the `user` namespace. Plain `jank run` of a file that `eval`s the same
`defmacro` string works too.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
