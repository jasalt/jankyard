# A `loop` that always recurs fails to compile: `'break' statement not in loop or switch statement`

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#1058](https://github.com/jank-lang/jank/issues/1058) (`recur` without temporaries), [#815](https://github.com/jank-lang/jank/issues/815) (`fn` + `recur` crash).

Local context: jankyard's `gtk-test` runs the GTK main loop and first wrote it as an exitless `loop`, which failed to AOT-compile. It now uses `while` with a real condition.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** A `loop` that always recurs fails to compile: `'break' statement not in loop or switch statement`

## Description

A `loop` whose body has no branch that exits, so every path ends in `recur`,
generates C++ with a `break` outside any loop, and clang rejects it. An
endless loop is an ordinary thing to write: an event loop, a server's accept
loop, a worker.

Functions are compiled lazily by default, so the error appears when the
function is first called, or when it is defined under `--eager` or AOT
compilation. Called on a `future`, the compile error terminates the process.

## Reproduction steps

`repro.jank`:

```clojure
;; A loop whose body always recurs, with no branch that exits, fails to
;; compile: the generated C++ has a `break` outside any loop. Run with --eager
;; (functions are compiled lazily by default, on their first call).
(ns repro)

(defn forever []
  (loop []
    (recur)))

(println "defined forever")
```

`control.jank`:

```clojure
;; The same loop with a branch that exits compiles.
(ns control)

(defn bounded []
  (loop [i 0]
    (when (< i 10)
      (recur (inc i)))))

(bounded)
(println "defined and ran bounded")
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
for f in repro control; do
  "$JANK" --eager run "$f.jank"
  echo "$f.jank exit status: $?"
done
```

Actual:

```text
In file included from <<< inputs >>>:1:
/build/source/compiler+runtime/src/jank/clojure/core.jank:3597:2: error: 'break' statement not in loop or switch statement
 3597 |  break; }
      |  ^
error: Parsing failed.
─ codegen/internal-failure ─────────────────────────────────────────────────────
error: Unable to compile C++ source.

  6  │ (defn forever []
     │ ^ Found here.
repro.jank exit status: 1
defined and ran bounded
control.jank exit status: 0
```

Expected: `forever` compiles, as `bounded` does.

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

The reported location, `core.jank:3597`, is the `loop` macro's expansion
`(loop* ...)`, not the user's code. The code snippet below it does point at
the right `defn`. Called lazily on a `future` instead of with `--eager`, the
same function dumps core (exit status 139 under `timeout`), since the compile
error is thrown on the future's thread.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
