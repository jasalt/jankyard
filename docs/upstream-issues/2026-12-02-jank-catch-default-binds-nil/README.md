# `(catch :default e ...)` binds `e` to nil, so the exception can't be inspected or rethrown

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related: [#1029](https://github.com/jank-lang/jank/issues/1029) (open: move `error_ref` into `exception_info`), [#558](https://github.com/jank-lang/jank/issues/558) (closed: catch specific types), [#981](https://github.com/jank-lang/jank/issues/981) (closed: catching unknown exceptions).
Related in jankifier's repros: [LV7](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L3756) (read, analysis and load errors are `jank::error_ref`, which no `(catch ... e)` of an object sees). Same root as #1029.

Local context: glimmer's `on-throw` (run a cleanup, then let any exception continue) and jank-time-tracker's `failure` (any exception's message) can't use the catch-all, so they use `finally` with a completion flag and three typed `catch` clauses.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** `(catch :default e ...)` binds `e` to nil, so the exception can't be inspected or rethrown

## Description

`(catch :default e ...)` catches all three kinds of exception jank code can
throw: thrown values (`object_ref`), jank runtime errors (`jank.error_ref`)
and C++ exceptions. But it binds `e` to nil in every case. So code that must
handle any exception can't log what it caught, and `(throw e)` throws nil
instead of rethrowing the original.

## Reproduction steps

`repro.jank`:

```clojure
;; (catch :default e ...) catches all three kinds of exception jank code can
;; throw, but binds e to nil, so it can't be inspected or rethrown.
(ns repro)

(println "a thrown value:   " (pr-str (try (throw (ex-info "boom" {:a 1})) (catch :default e e))))
(println "a runtime error:  " (pr-str (try (cpp/cast cpp/int (str "one")) (catch :default e e))))
(println "a C++ exception:  " (pr-str (try (+ 1 "one") (catch :default e e))))
(println "rethrown, caught: "
         (pr-str (try
                   (try (throw (ex-info "boom" {:a 1}))
                        (catch :default e (throw e)))
                   (catch cpp/jank.runtime.object_ref e [:object_ref e])
                   (catch cpp/jank.error_ref e [:error_ref (str (.-message (cpp/* e)))])
                   (catch cpp/std.exception e [:std.exception (str (.what e))]))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
```

Actual:

```text
a thrown value:    nil
a runtime error:   nil
a C++ exception:   nil
rethrown, caught:  [:object_ref nil]
```

Expected: `e` is the thrown value when it is a jank value, so `(throw e)` rethrows it.
For a runtime error or a C++ exception, `e` is something with a message, e.g.
an `ex-info`. Alternatively, a way to rethrow what was caught, like `(throw)`
with no argument.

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

#1029 would make jank runtime errors catchable as `object_ref`, which would
cover two of the three kinds with one typed clause. C++ exceptions would still
need the catch-all.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
