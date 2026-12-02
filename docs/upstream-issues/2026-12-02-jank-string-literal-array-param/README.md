# A string literal passed to a `const char (&)[N]` parameter fails to compile: the generated C++ passes a `const char *`

Status: found 2026-12-02 while probing Qt's `QString::fromUtf8` and
`std::filesystem::path` from jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (string literal, char array, `const char (&)`,
`QByteArrayView`, `string_view`). Related, closed:
[#1023](https://github.com/jank-lang/jank/issues/1023) (a literal's array type
in generated C++, for an `if` returning literals).

Local context: `(cpp/QString.fromUtf8 "abc")` and `(cpp/QByteArrayView. "abc")`
fail this way, through `QByteArrayView`'s constructor template taking
`const Char (&)[Size]`.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** A string literal passed to a `const char (&)[N]` parameter fails to compile: the generated C++ passes a `const char *`

## Description

Analysis accepts a string literal for a parameter that takes a reference to a
`char` array, as C++ does, and picks that overload. The generated C++ first
binds the literal to a local with `auto v1("abc")`, which decays it to
`const char *`, and passes the local. Clang then finds no matching function,
or, where jank converts the argument for a constructor, rejects the cast jank
writes: `static_cast<const char &[5]>(v1)`, which also spells the type
`const char (&)[5]` wrongly.

C++ APIs that take a literal by array reference are common: the
`std::filesystem::path` constructors from a source, Qt's `QByteArrayView` (so
`QString::fromUtf8("abc")`), and templates that deduce a literal's length.

## Reproduction steps

`repro.jank`:

```clojure
;; A string literal passed where C++ takes a reference to a char array passes
;; analysis, but the generated C++ passes a `const char *` and doesn't compile.
(ns repro
  (:include "cstring" "filesystem"))

(cpp/raw "
inline std::size_t by_pointer(char const * const s) { return std::strlen(s); }
template <std::size_t N>
inline std::size_t by_array(char const (&s)[N]) { return N - 1; }
")

(doseq [[label form] [["const char *" "(cpp/by_pointer \"abc\")"]
                      ["const char (&)[N]" "(cpp/by_array \"abc\")"]
                      ["std::filesystem::path" "(str (.string (cpp/std.filesystem.path. \"/tmp\")))"]]]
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
const char * => 3
const char (&)[N] => error: Unable to compile C++ source.
std::filesystem::path => error: Unable to compile C++ source.
```

The C++ errors, printed before that:

```text
nil:1:11: error: no matching function for call to 'by_array'
    1 | auto &&v2(by_array(v1));
      |           ^~~~~~~~
repro.jank:9:20: note: candidate template ignored: could not match 'char[N]' against 'const char *'
    9 | inline std::size_t by_array(char const (&s)[N]) { return N - 1; }
      |                    ^
error: Parsing failed.
nil:1:51: error: 'type name' declared as array of references of type 'const char &'
    1 | std::filesystem::path v2 (static_cast<const char &[5]>(v1));
      |                                                   ^
error: Parsing failed.
```

Expected: `3`, `3` and `/tmp`, as the same calls give in C++.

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

The local comes from the `cpp_literal` codegen in `codegen/cpp_processor.cpp`
(`auto {}({});`). `auto &&` would keep the literal's type,
`const char (&)[4]`. Passing a `std::string` works around it:
`(cpp/std.filesystem.path. (cpp/cast cpp/std.string "/tmp"))`.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
