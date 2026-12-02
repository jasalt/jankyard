# `cpp/cast` and `cpp/unsafe-cast` reject base-to-derived pointer casts that `static_cast` allows

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#482](https://github.com/jank-lang/jank/issues/482) (`void*` to `char*`), [#488](https://github.com/jank-lang/jank/issues/488) (type casting mismatch).

Local context: glimmer-qt keeps widgets as `QWidget*`, and every setter that needs a `QLineEdit*` or `QLabel*` is a small C++ helper in a header, because jank can't downcast.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** `cpp/cast` and `cpp/unsafe-cast` reject base-to-derived pointer casts that `static_cast` allows

## Description

The book describes `cpp/cast` as closely mapping to `static_cast`, and
`cpp/unsafe-cast` as a combination of `static_cast`, `reinterpret_cast` and
`const_cast`. Both reject casting a `shape*` to a `circle*`, where `circle`
derives from `shape`. In C++ that is a valid `static_cast`, and it's the
usual way to get back to the concrete type of an object held through its
base, as UI toolkits do (`QWidget*` to `QLineEdit*`).

## Reproduction steps

`repro.jank`:

```clojure
;; Downcasting a base-class pointer to a derived-class pointer, which C++
;; static_cast allows, is rejected by both cpp/cast and cpp/unsafe-cast.
(ns repro)

(cpp/raw "
struct shape { virtual ~shape() = default; };
struct circle : shape { int radius{ 42 }; };
inline shape *make_shape() { return new circle{}; }
/* The same downcast, in C++: compiles and works. */
inline int radius_in_cpp(shape * const s) { return static_cast<circle *>(s)->radius; }
")

(println "in C++:" (cpp/radius_in_cpp (cpp/make_shape)))

(doseq [[label form] [["cpp/cast" "(let [c (cpp/cast (:* cpp/circle) (cpp/make_shape))] (.-radius c))"]
                      ["cpp/unsafe-cast" "(let [c (cpp/unsafe-cast (:* cpp/circle) (cpp/make_shape))] (.-radius c))"]]]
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
in C++: 42
cpp/cast => error: Invalid cast from `shape*` to `circle*`. This is impossible considering both constructors and any specializations of 'jank::runtime::convert'.
cpp/unsafe-cast => error: Invalid unsafe-cast from `shape*` to `circle*`.
```

Expected: both print 42, as `static_cast<circle *>(s)` does in C++.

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

With Qt, `qobject_cast<T>` is the checked alternative, but calling it from
jank hits a separate problem: there seems to be no way to pass explicit
template arguments to a free function template (drafted alongside this one,
`2026-12-02-jank-explicit-function-template-args`). Together they leave no
way to downcast from jank.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
