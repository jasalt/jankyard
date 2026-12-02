# No way to call a free function template with explicit template arguments (e.g. `qobject_cast<T>(o)`)

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#531](https://github.com/jank-lang/jank/issues/531) (member function templates with explicit type parameters), [#1144](https://github.com/jank-lang/jank/issues/1144) (DSL in call position for member function templates).

Local context: glimmer-qt needs `qobject_cast<T>` and wraps each instantiation in a C++ helper.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** No way to call a free function template with explicit template arguments (e.g. `qobject_cast<T>(o)`)

## Description

A free function template whose template argument can't be deduced from its
arguments has to be called with an explicit one: `qobject_cast<T>(o)`,
`std::get<I>(t)`, `std::any_cast<T>(a)`, `std::make_shared<T>(...)`. The book's
DSL builds template instantiations of types, and #531 added explicit template
arguments for member function templates, but I found no form that works for
a free function template. If there is one, a pointer to it would settle this.

## Reproduction steps

`repro.jank`:

```clojure
;; A free function template whose template argument can't be deduced has to be
;; called with an explicit one, as qobject_cast<T>(o) is. There seems to be no
;; way to do that from jank.
(ns repro)

(cpp/raw "
struct shape { virtual ~shape() = default; };
struct circle : shape { int radius{ 42 }; };
inline shape *make_shape() { return new circle{}; }
template <typename T>
T *as(shape * const s) { return static_cast<T *>(s); }
/* In C++: as<circle>(s) */
inline int radius_in_cpp(shape * const s) { return as<circle>(s)->radius; }
")

(println "in C++:" (cpp/radius_in_cpp (cpp/make_shape)))

(doseq [[label form] [["(#cpp (as circle) s)" "(let [s (cpp/make_shape)] (.-radius (#cpp (as circle) s)))"]
                      ["((#cpp (as circle)) s)" "(let [s (cpp/make_shape)] (.-radius ((#cpp (as circle)) s)))"]
                      ["(cpp/as (:* cpp/circle) s)" "(let [s (cpp/make_shape)] (.-radius (cpp/as (:* cpp/circle) s)))"]]]
  (println label "=>"
           (try (eval (read-string form))
                (catch cpp/jank.error_ref e (str "error: " (.-message (cpp/* e))))
                (catch cpp/jank.runtime.object_ref e (str "thrown: " (ex-message e))))))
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
(#cpp (as circle) s) => error: No matching overload of the `as` function was found for this call.
((#cpp (as circle)) s) => error: No matching overload of the `as` function was found for this call.
(cpp/as (:* cpp/circle) s) => error: No matching overload of the `get` function was found for this call.
```

Expected: some form calls `as<circle>(s)` and prints 42.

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

The third attempt isn't expected to work, but its error names a `get`
function that appears nowhere in the code, which looks like a separate small
problem in the error message.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
