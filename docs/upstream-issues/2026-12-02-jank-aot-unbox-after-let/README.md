# An `-O2` AOT build fails to compile a fn that unboxes inside a `let` and again after it: "use of undeclared identifier"

Status: found 2026-12-02 while moving glimmer-qt's container operations to
jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (`undeclared identifier`, unbox, AOT). Related,
closed: [#980](https://github.com/jank-lang/jank/issues/980) (an undeclared
local in a vector with a `throw`), [#1061](https://github.com/jank-lang/jank/issues/1061)
(`cpp/delete` in tail position).

Local context: glimmer-qt's `ptr` macro unboxes a widget's `QWidget*`. A
child operation such as `#(.addWidget (layout-of (ptr %1)) (ptr %2))`, where
`layout-of` is a macro with a `let`, broke the AOT build. Unboxing every
widget first, in the fn's outermost `let`, works around it.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`. It runs the module under the JIT, then builds and
runs it ahead of time at `-O2`.

---

## Issue draft

**Title:** An `-O2` AOT build fails to compile a fn that unboxes inside a `let` and again after it: "use of undeclared identifier"

## Description

A fn that does a `cpp/unbox` inside a `let` in argument position, and then
another `cpp/unbox` from the same macro after that `let`, runs under the JIT
and builds ahead of time at the default optimization level. At `-O2`, the
generated C++ doesn't compile: the second unbox passes
`jank_unbox_with_source` a local that the first one declared inside the
`let`'s block, where it's out of scope.

## Reproduction steps

`src/repro/main.jank`:

```clojure
;; Built ahead of time at -O2, a fn that unboxes inside a let and then unboxes
;; again with the same macro after the let doesn't compile: the generated C++
;; reuses a local that only exists inside the let's block. The JIT runs it, and
;; so does an AOT build at the default optimization level.
(ns repro.main)

(cpp/raw "inline int add(int const * const a, int const * const b) { return *a + *b; }")

(defmacro ptr [b]
  `(cpp/unbox (:* cpp/int) ~b))

(defn sum [a b]
  (cpp/add (let [p (ptr a)] p) (ptr b)))

(defn -main [& _]
  (println "sum:" (sum (cpp/box (cpp/new cpp/int 2)) (cpp/box (cpp/new cpp/int 3)))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank). Runs the module under the JIT, then builds it AOT at -O2.
cd "$(dirname "$0")" || exit 1
JANK=${JANK:-jank}
echo "JIT:"
"$JANK" --module-path src run-main repro.main
echo "AOT:"
"$JANK" -O2 --module-path src compile repro.main --name repro && ./target/repro
```

Actual:

```text
JIT:
sum: 5
AOT:
src/repro/main.jank:10:78: error: use of undeclared identifier 'v2'
   10 | auto v6{ static_cast<int *>(jank_unbox_with_source("int *", b.erase().raw(), v2.erase().raw())) };
      |                                                                              ^~
1 error generated.
─ aot/internal-failure ─────────────────────────────────────────────────────────
error: Compiled module 'repro.main' not found.

https://book.jank-lang.org/reference/error/aot/internal-failure.html
```

Built with `compile` and no `-O`, the binary prints `sum: 5`.

Expected: the `-O2` build compiles and prints `sum: 5` too.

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

In the generated C++ for glimmer-qt, the local in question was the source
constant the unbox passes for its error message (`auto const v4(const_3731)`):
declared on the first unbox, inside the `let`'s block, and reused by the
next. Both unboxes come from one macro, so their source constants are the same
value.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
