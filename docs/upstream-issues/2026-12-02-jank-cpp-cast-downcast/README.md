# `cpp/cast` rejects conversions that `static_cast` allows: base-to-derived pointers, integers to enums, scoped enums to integers

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (cast, downcast, enum). Related, closed: [#482](https://github.com/jank-lang/jank/issues/482) (`void*` to `char*`), [#488](https://github.com/jank-lang/jank/issues/488) (type casting mismatch).

Local context: glimmer-qt keeps widgets as `QWidget*`. Its operations that
need a `QBoxLayout*` or `QSplitter*` were C++ helpers until a workaround turned
up for QObject classes (see Additional context). Its font weight and size
policy setters, and jank-time-tracker's permission bits, stayed in C++ because
`cpp/cast` refused `int` to `QFont::Weight` and `std::filesystem::perms` to
`int`. `cpp/unsafe-cast` does those two.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** `cpp/cast` rejects conversions that `static_cast` allows: base-to-derived pointers, integers to enums, scoped enums to integers

## Description

The book describes `cpp/cast` as closely mapping to `static_cast`, and
`cpp/unsafe-cast` as a combination of `static_cast`, `reinterpret_cast` and
`const_cast`. `cpp/cast` rejects three conversions that `static_cast` allows:

- A base-class pointer to a derived-class pointer: `shape*` to `circle*`,
  where `circle` derives from `shape`. That's the usual way back to the
  concrete type of an object held through its base, as UI toolkits do
  (`QWidget*` to `QLineEdit*`). `cpp/unsafe-cast` rejects it too.
- An integer to an enum: `int` to `QFont::Weight`.
- A scoped enum to an integer: `std::filesystem::perms` to `int`.

`cpp/unsafe-cast` does both enum conversions.

## Reproduction steps

`repro.jank`:

```clojure
;; cpp/cast rejects conversions that C++ static_cast allows: a base-class
;; pointer to a derived-class pointer, an integer to an enum, and a scoped
;; enum to an integer. cpp/unsafe-cast does the enum conversions, but not the
;; downcast.
(ns repro)

(cpp/raw "
struct shape { virtual ~shape() = default; };
struct circle : shape { int radius{ 42 }; };
inline shape *make_shape() { return new circle{}; }
/* The same downcast, in C++: compiles and works. */
inline int radius_in_cpp(shape * const s) { return static_cast<circle *>(s)->radius; }

enum weight { light = 300, bold = 700 };
enum class perms : unsigned { none = 0, owner_read = 0400 };
inline int weight_value(weight const w) { return w; }
inline perms owner_read() { return perms::owner_read; }
")

(println "in C++:" (cpp/radius_in_cpp (cpp/make_shape)))

(doseq [[label form] [["downcast, cpp/cast" "(let [c (cpp/cast (:* cpp/circle) (cpp/make_shape))] (.-radius c))"]
                      ["downcast, cpp/unsafe-cast" "(let [c (cpp/unsafe-cast (:* cpp/circle) (cpp/make_shape))] (.-radius c))"]
                      ["int to enum, cpp/cast" "(let [i (cpp/cast cpp/int 700)] (cpp/weight_value (cpp/cast cpp/weight i)))"]
                      ["int to enum, cpp/unsafe-cast" "(let [i (cpp/cast cpp/int 700)] (cpp/weight_value (cpp/unsafe-cast cpp/weight i)))"]
                      ["scoped enum to int, cpp/cast" "(cpp/cast cpp/int (cpp/owner_read))"]
                      ["scoped enum to int, cpp/unsafe-cast" "(cpp/unsafe-cast cpp/int (cpp/owner_read))"]]]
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
downcast, cpp/cast => error: Invalid cast from `shape*` to `circle*`. This is impossible considering both constructors and any specializations of 'jank::runtime::convert'.
downcast, cpp/unsafe-cast => error: Invalid unsafe-cast from `shape*` to `circle*`.
int to enum, cpp/cast => error: Invalid cast from `int` to `weight`. This is impossible considering both constructors and any specializations of 'jank::runtime::convert'.
int to enum, cpp/unsafe-cast => 700
scoped enum to int, cpp/cast => error: Invalid cast from `perms` to `int`. This is impossible considering both constructors and any specializations of 'jank::runtime::convert'.
scoped enum to int, cpp/unsafe-cast => 256
```

Expected: `cpp/cast` gives what `static_cast` gives in C++: 42 for the
downcast, 700 for the integer to enum, and 256 for the scoped enum to integer.
`cpp/unsafe-cast` also does the downcast.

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

`analyze_cpp_cast` accepts a cast when the target type can be constructed
from the value, when the value converts to it implicitly, or for a pointer to
`void`. `static_cast` also allows the inverse of an implicit conversion (base
to derived, integer to enum) and a scoped enum to an integer. Clang's own
check for `static_cast` could decide this.

With Qt, `qobject_cast<T>` is the checked alternative to a downcast, but
calling it from jank hits a separate problem: there seems to be no way to pass
explicit template arguments to a free function template (drafted alongside
this one, `2026-12-02-jank-explicit-function-template-args`). A member
template can take them, though, and for QObject classes
`QVariant::value<T *>()` checks the class as `qobject_cast` does:

```clojure
(let [e (#cpp (QVariant.value (:* QLineEdit)) (cpp/QVariant.fromValue w))]
  ;; nullptr unless w is a QLineEdit
  ...)
```

glimmer-qt downcasts that way now. It doesn't help for classes outside Qt's
meta-object system, such as `circle` above.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
