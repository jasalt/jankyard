# Member call `(.f x y)` is ambiguous when the class also has a static `f(a, b)`

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#1134](https://github.com/jank-lang/jank/issues/1134) (template substitution with trait conversions).

Local context: `(.compare a b)` on two `QString`s fails with "This call is ambiguous between 5 different overloads." `QString` declares `compare` both as members and as statics.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** Member call `(.f x y)` is ambiguous when the class also has a static `f(a, b)`

## Description

For a member call `(.f x y)`, jank appears to consider a static member
function of the same name as a candidate, with `x` as its first argument, and
then reports the call as ambiguous. In C++, `x.f(y)` can only call `f(y)`: a
static member called through an object doesn't take the object as an
argument, so `f(a, b)` isn't viable with one argument.

## Reproduction steps

`repro.jank`:

```clojure
;; (.f x y) on a class with a member f(y) and a static f(a, b) is reported as
;; ambiguous. In C++, x.f(y) can only mean the member: a static member called
;; through an object doesn't take the object as an argument. QString::compare
;; has this shape.
(ns repro)

(cpp/raw "
struct text {
  int f(text const &) const { return 1; }
  static int f(text const &, text const &) { return 2; }
};
/* In C++: x.f(y) */
inline int f_in_cpp() { text const x, y; return x.f(y); }
")

(println "in C++:" (cpp/f_in_cpp))
(println "(.f x y) =>"
         (try (eval (read-string "(let [x (cpp/text.) y (cpp/text.)] (.f x y))"))
              (catch cpp/jank.error_ref e (str "error: " (.-message (cpp/* e))))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
```

Actual:

```text
in C++: 1
(.f x y) => error: This call is ambiguous between 2 different overloads.
```

Expected: `(.f x y)` returns 1.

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

Without the static overload the same call works. The case we met is
`QString::compare`, which has member overloads `compare(const QString &,
Qt::CaseSensitivity = ...)` and others, and static ones such as `compare(const
QString &, const QString &, Qt::CaseSensitivity = ...)`.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
