# A member function template called with explicit template arguments ignores its default arguments

Status: found 2026-12-02 calling `QObject::findChild<QWidget *>` from jank;
not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (default argument, member template). Related,
closed: [#525](https://github.com/jank-lang/jank/issues/525) (default
*template* arguments of a class template), [#531](https://github.com/jank-lang/jank/issues/531)
and [#1144](https://github.com/jank-lang/jank/issues/1144) (calling member
function templates).

Local context: glimmer-qt's automation calls
`(#cpp (QObject.findChild (:* QWidget)) root name cpp/Qt.FindChildrenRecursively)`
and `findChildren` with every argument spelled out.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** A member function template called with explicit template arguments ignores its default arguments

## Description

A member function template called through the C++ DSL, as in
`(#cpp (scaler.get int) obj 4)`, has to be given every argument: the call
fails when it leaves out one that has a default. A plain member function's
defaults apply as in C++. Many C++ APIs have such defaults, as Qt's
`findChild<T>(name, options = FindChildrenRecursively)`.

## Reproduction steps

`repro.jank`:

```clojure
;; A member function template called with explicit template arguments doesn't
;; get its default function arguments: the call must pass them all. A plain
;; member function's defaults apply.
(ns repro)

(cpp/raw "
struct scaler
{
  int plain(int const x, int const by = 10) const { return x * by; }
  template <typename T>
  T get(int const x, int const by = 10) const { return static_cast<T>(x * by); }
};
")

(doseq [[label form] [["plain member, default used" "(.plain (cpp/scaler.) 4)"]
                      ["member template, all arguments" "(#cpp (scaler.get int) (cpp/scaler.) 4 10)"]
                      ["member template, default used" "(#cpp (scaler.get int) (cpp/scaler.) 4)"]]]
  (println label "=>"
           (try (eval (read-string form))
                (catch cpp/jank.error_ref e (str "error: " (.-message (cpp/* e)))))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
```

Actual:

```text
plain member, default used => 40
member template, all arguments => 40
member template, default used => error: Unable to call function with 2 arguments since it expects 3 arguments instead.
```

Expected: the third call gives 40, as `obj.get<int>(4)` does in C++.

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

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
