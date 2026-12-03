# Process exit destroys the JIT while another thread is still using it (SIGSEGV)

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, different mechanism: [#854](https://github.com/jank-lang/jank/issues/854) (thread_local destructors at exit).
Possibly related in jankifier's repros: [S1](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L4032) under "Left out" (a crash at exit after printing an exception, "might be #854"; no mechanism given).

Local context: two `gui-dev` sessions of jank-time-tracker (a Qt app run with `jank run-main` and an nREPL server) segfaulted when `-main` returned while an nREPL eval was in flight. The segfault replaced the error that had ended `-main`.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** Process exit destroys the JIT while another thread is still using it (SIGSEGV)

## Description

When the main program returns (`jank run` reaching the end of the file, or
`-main` returning or throwing under `run-main`), `jank_init_dynamic` destroys
the clang interpreter and LLVM's JIT state (`llvm::llvm_shutdown_obj`) while
other threads keep running. A thread that is analyzing, compiling or running
JIT code at that moment (a `future`, an nREPL client thread) then touches
freed state and the process segfaults.

Ending the program with `exit()` skips the teardown, but its exit handlers
abort the process now and then while the other thread is still evaluating.
`_exit()` after flushing stdout exited cleanly every time.

## Reproduction steps

`repro.jank`:

```clojure
;; A future is JIT-compiling code when the main program ends. jank tears the
;; JIT down as it returns, under that thread, which then segfaults.
(ns repro)

(defn work []
  (loop [i 0]
    (when (< i 1000000)
      (eval (list 'fn [] i))
      (recur (inc i)))))

(future (work))
(eval '(defn warm [] 1))
(println "main program done; a future is still JIT-compiling")
```

`exit.jank`:

```clojure
;; The same, ending with exit().
(ns exit
  (:include "cstdlib"))

(defn work []
  (loop [i 0]
    (when (< i 1000000)
      (eval (list 'fn [] i))
      (recur (inc i)))))

(future (work))
(eval '(defn warm [] 1))
(println "main program done; calling exit()")
(cpp/exit 0)
```

`workaround.jank`:

```clojure
;; The same, ending with _exit(), which skips both the JIT teardown and the
;; exit handlers. (exit() is not enough: its handlers abort the process while
;; the future is still evaluating.)
(ns workaround
  (:include "cstdio" "unistd.h"))

(defn work []
  (loop [i 0]
    (when (< i 1000000)
      (eval (list 'fn [] i))
      (recur (inc i)))))

(future (work))
(eval '(defn warm [] 1))
(println "main program done; calling _exit()")
(cpp/fflush cpp/stdout)
(cpp/_exit 0)
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Run both programs and print their exit statuses. Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
for f in repro exit workaround; do
  "$JANK" run "$f.jank"
  echo "$f.jank exit status: $?"
done
```

`repro.jank` segfaulted in 8 of 8 runs, `exit.jank` aborted in 2 of 6 runs
(exit status 134, `terminate called after throwing an instance of
'jtl::ref<jank::error::base>'`), and `workaround.jank` exited with 0 in 5 of 5.

Actual:

```text
repro.jank exit status: 139
main program done; calling exit()
exit.jank exit status: 0
main program done; calling _exit()
workaround.jank exit status: 0

From the core dump of repro.jank (gdb, trimmed):

Thread 2 (the main thread):
#5  clang::Interpreter::~Interpreter()
#7  CppImpl::InterpreterInfo::~InterpreterInfo()
#10 llvm::llvm_shutdown()
#11 jank_init_dynamic ()
Thread 1 (the future, where it crashed):
#0  jank::analyze::cpp_util::is_trait_convertible(jtl::ptr<void>) ()
#1  jank::analyze::processor::analyze_fn_arity(...)
#8  jank::runtime::context::eval(...)
#10 repro$work_1_0 at repro.jank:8
```

Expected: the process exits with status 0, or with the status of the error that ended the program, whatever other threads are doing.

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

We hit it with a Qt app run under `jank run-main` with an nREPL server
started by `jank.nrepl.server.core/background-main`. When the Qt event loop
ended (here because a handler threw), `-main` threw and an nREPL client
thread in the middle of an eval segfaulted the process, so the original
exception was never seen. Two core dumps from those sessions show the same
pair of stacks: the main thread in `llvm_shutdown()` called from
`jank_init_dynamic`, and the nREPL thread in unmapped JIT code.

`llvm::llvm_shutdown_obj` is in `jank_init_dynamic` in
`compiler+runtime/src/cpp/jank/c_api_dynamic.cpp`. Not tearing the JIT down at
process exit (the operating system reclaims it), or stopping other threads
first, would avoid the race.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
