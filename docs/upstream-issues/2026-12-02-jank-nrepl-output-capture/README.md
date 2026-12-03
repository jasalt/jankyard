# nREPL output capture redirects the whole process's stdout and stderr, taking other threads' output

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related nREPL issues found: [#1169](https://github.com/jank-lang/jank/issues/1169), [#1022](https://github.com/jank-lang/jank/issues/1022) (both closed, not about output).
Same finding in jankifier's repros: [N4 and N5](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L126) under "Corrupts data" (two connections swap `:out` in 20 of 20 rounds; afterwards the server's stdout can point at a deleted temp file). Not reported there either.

Local context: in a Qt app under nREPL, messages the GUI thread printed while an unrelated eval was running arrived in that eval's reply, and nothing reached the terminal.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** nREPL output capture redirects the whole process's stdout and stderr, taking other threads' output

## Description

To capture an eval's output, `jank.nrepl.server.capture` redirects the
process's file descriptors 1 and 2 to a temporary file for as long as the eval
runs (`dup2`). Anything any other thread writes in that window, such as a UI
thread, a `future` or a logger, goes into that eval's reply as `:out`/`:err`
and never reaches the process's own stdout or stderr.

## Reproduction steps

`src/repro/core.jank`:

```clojure
(ns repro.core
  "An nREPL server, and a background thread writing a line to stderr every
  200 ms, as a GUI thread or a worker might."
  (:require [jank.nrepl.server.core :as nrepl])
  (:include "cstdio" "unistd.h"))

(defn -main [& _]
  (when-let [err @(nrepl/background-main)]
    (throw err))
  (future
    (loop [i 0]
      (when (< i 300)
        (cpp/fputs (str "background line " i "\n") cpp/stderr)
        (cpp/usleep 200000)
        (recur (inc i)))))
  (cpp/usleep 60000000))
```

`client.py`:

```python
#!/usr/bin/env python3
"""Send one eval to the nREPL server in .nrepl-port and print every reply."""
import socket
import sys


def encode(x):
    if isinstance(x, int):
        return b"i%de" % x
    if isinstance(x, str):
        x = x.encode()
    if isinstance(x, bytes):
        return b"%d:%s" % (len(x), x)
    if isinstance(x, list):
        return b"l" + b"".join(encode(i) for i in x) + b"e"
    if isinstance(x, dict):
        return b"d" + b"".join(encode(k) + encode(v) for k, v in sorted(x.items())) + b"e"
    raise TypeError(x)


def decode(buf, i=0):
    c = buf[i:i + 1]
    if c == b"i":
        end = buf.index(b"e", i)
        return int(buf[i + 1:end]), end + 1
    if c in (b"l", b"d"):
        i += 1
        items = []
        while buf[i:i + 1] != b"e":
            item, i = decode(buf, i)
            items.append(item)
        if c == b"l":
            return items, i + 1
        return dict(zip(items[::2], items[1::2])), i + 1
    colon = buf.index(b":", i)
    n = int(buf[i:colon])
    return buf[colon + 1:colon + 1 + n].decode(), colon + 1 + n


port = int(open(".nrepl-port").read())
with socket.create_connection(("127.0.0.1", port)) as s:
    s.sendall(encode({"op": "eval", "code": sys.argv[1], "id": "1"}))
    buf = b""
    while True:
        chunk = s.recv(65536)
        if not chunk:
            break
        buf += chunk
        while buf:
            try:
                msg, used = decode(buf)
            except (ValueError, IndexError):
                break
            buf = buf[used:]
            shown = {k: v for k, v in msg.items() if k in ("out", "err", "value", "status")}
            print("reply:", shown)
            if "done" in msg.get("status", []):
                sys.exit(0)
```

`run.sh`:

```sh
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
```

Actual:

```text
--- replies to (do (cpp/usleep 1000000) :done):
reply: {}
reply: {'err': 'background line 8\nbackground line 9\nbackground line 10\nbackground line 11\nbackground line 12\n'}
reply: {'value': ':done'}
reply: {'status': ['done']}
--- the server's own output:
background line 0
...
background line 7
nREPL server started on port 41573 on host 127.0.0.1 - nrepl://127.0.0.1:41573
background line 13
...
```

Expected: the eval's reply carries only what the eval itself prints, and the
background thread's lines 8 to 12 stay in the server's own output, as they do
with Clojure's nREPL, which binds `*out*` and `*err*` for the eval's thread.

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

The lines a thread writes during an eval are moved, not copied: they go to
whichever client is evaluating, and if that client discards output they are
lost. Two evals running at once redirect the same two descriptors. I didn't
test that case.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
