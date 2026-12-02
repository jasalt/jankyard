# A C struct named like a function (`struct stat`, `struct sigaction`) can't be used from jank

Status: found 2026-12-02 while moving jank-time-tracker's C++ helpers to jank;
not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (`struct stat`, `sigaction`, tag, elaborated,
"A type was expected").

Local context: jank-time-tracker's test helper reading a file's permission
bits stayed in C++, because `struct stat` couldn't be named.
`std::filesystem::status` replaces it.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** A C struct named like a function (`struct stat`, `struct sigaction`) can't be used from jank

## Description

POSIX has structs that share their name with a function: `struct stat` and
`stat()`, `struct sigaction` and `sigaction()`, `struct statvfs` and
`statvfs()`. The function hides the struct, so C++ names the struct with its
tag keyword: `struct stat st;`.

jank finds the function wherever it looks the name up:

- `(cpp/stat.)` looks for an overload of the function `stat()`.
- `(cpp/new cpp/stat)` says a type was expected.
- Member access on `(cpp/sigaction.)` searches the function's type.

An alias declared in `cpp/raw` (`using stat_alias = struct stat;`) gets past
analysis. But the generated C++ spells the canonical type without its keyword
(`stat v2{ };`), which doesn't compile.

## Reproduction steps

`repro.jank`:

```clojure
;; POSIX has structs named like functions: struct stat and stat(), struct
;; sigaction and sigaction(). C++ names the struct with its tag keyword; jank
;; finds the function, and an alias doesn't help.
(ns repro
  (:include "sys/stat.h" "signal.h"))

(cpp/raw "
/* The same in C++: compiles and works. */
inline unsigned mode_in_cpp(char const * const path)
{
  struct stat st{};
  ::stat(path, &st);
  return st.st_mode;
}
using stat_alias = struct stat;
")

(println "in C++:" (cpp/mode_in_cpp "/"))

(doseq [[label form] [["(cpp/stat.)" "(let [st (cpp/stat.)] (cpp/stat \"/\" (cpp/& st)) (.-st_mode st))"]
                      ["(cpp/new cpp/stat)" "(let [st (cpp/new cpp/stat)] (cpp/stat \"/\" st) (.-st_mode st))"]
                      ["an alias, (cpp/stat_alias.)" "(let [st (cpp/stat_alias.)] (cpp/stat \"/\" (cpp/& st)) (.-st_mode st))"]
                      ["(cpp/sigaction.)" "(let [sa (cpp/sigaction.)] (.-sa_flags sa))"]]]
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
in C++: 16877
(cpp/stat.) => error: No matching overload of the `stat` function was found for this call.
(cpp/new cpp/stat) => error: A type was expected here.
an alias, (cpp/stat_alias.) => error: Unable to compile C++ source.
(cpp/sigaction.) => error: Unable to find any members within `int (*)(int, const struct sigaction *__restrict, struct sigaction *__restrict) noexcept(true)`.
```

The C++ error for the alias, printed before that:

```text
nil:1:1: error: must use 'struct' tag to refer to type 'stat' in this scope
    1 | stat v2{ };
      | ^
      | struct 
/nix/store/lbjwxax9n0457lgd83rqwpd1l9lgfl7r-glibc-2.42-84-dev/include/sys/stat.h:205:12: note: struct 'stat' is hidden by a non-type declaration of 'stat' here
  205 | extern int stat (const char *__restrict __file,
      |            ^
error: Parsing failed.
```

Expected:

- Where jank expects a type (`cpp/new`, `cpp/cast`, a constructor call
  `(cpp/stat.)`), it finds the struct when the name also names a function.
  Alternatively, the DSL could have a form for the tag, such as
  `(:struct stat)`.
- Generated C++ spells such a type with its keyword, `struct stat`, also when
  it was reached through an alias.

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

Type names in generated code come from `cpp_util::get_qualified_type_name`,
which uses CppInterOp's qualified name and drops the tag keyword. That's
right for C++ classes, but not for a struct that a function hides. The
function `stat` and the struct `stat` are both in the global namespace, so a
`::` prefix doesn't help here.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
