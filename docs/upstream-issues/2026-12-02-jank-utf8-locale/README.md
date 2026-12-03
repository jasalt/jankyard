# Non-ASCII characters depend on the process locale: under `LANG=C`, `(char 233)` throws, `int` gives 0 and the reader rejects UTF-8

Status: found 2026-12-02 while checking why `(int (nth s i))` gave 0 in
jank-time-tracker; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (locale, `LANG`, `LC_CTYPE`, `mbrtowc`, Unicode,
UTF-8). Related, closed: [#277](https://github.com/jank-lang/jank/issues/277)
(the same lexer error, on macOS).
Related in jankifier's repros, a different locale bug: [LU82](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L3720) (reading any `#inst` throws where the `en_US.UTF-8` locale isn't installed).

Local context: jank-time-tracker's `view_model.jank` and `qt.jank` have literals
such as `"Loading tasks…"`, so they don't compile where `LANG` is unset.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`. It runs `repro.jank` twice, under `LANG=C.UTF-8` and
`LANG=C`.

---

## Issue draft

**Title:** Non-ASCII characters depend on the process locale: under `LANG=C`, `(char 233)` throws, `int` gives 0 and the reader rejects UTF-8

## Description

jank converts between UTF-8 and code points with the C library's multibyte
functions: the lexer (`convert_to_codepoint` in `read/lex.cpp`) and
`character::to_integer` call `std::mbrtowc`, and `jtl::to_char` calls
`std::wcrtomb`. Those follow `LC_CTYPE`, and on Linux and macOS
`jank_init_base` takes the locale from the environment
(`std::locale::global(std::locale(""))`). A process without `LANG` or `LC_*`
runs in the C locale, as in most container images, systemd services and CI
runners. There, no byte above 0x7F starts a character:

- `(char 233)` throws "Unfinished character: 233".
- `(int c)` is 0 for every non-ASCII character `c`.
- The reader rejects non-ASCII string and character literals, in source files
  as in `read-string`: a file containing `"café"` doesn't load
  (`lex/unterminated-string`).

`seq` on a string still yields the right characters, since it decodes with
`jtl::utf8_range`, and `clojure.data.json` reads and writes UTF-8 correctly.

## Reproduction steps

`repro.jank` is ASCII only, so that it loads in any locale:

```clojure
;; jank decodes and encodes UTF-8 through the C library's multibyte functions,
;; which follow the process locale. This file is ASCII only, so that it can be
;; read in any locale: "cafe" with an e acute comes from C++ as UTF-8 bytes.
(ns repro)

(cpp/raw "inline char const *cafe() { return \"caf\\xc3\\xa9\"; }")
(def cafe (str (cpp/cafe)))

(println "LANG:" (str (cpp/getenv "LANG")) " text:" cafe)
(doseq [form ['(seq cafe)
              '(int (last (seq cafe)))
              '(char 233)
              '(int \u00e9)
              '(read-string (str "\"" cafe "\""))
              '(read-string (str "\\" (last (seq cafe))))]]
  (println (pr-str form) "=>"
           (try (pr-str (eval form))
                (catch cpp/jank.error_ref e (str "error: " (.-message (cpp/* e))))
                (catch cpp/std.exception e (str "exception: " (.what e))))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank). Runs the reproduction under a UTF-8 and the C locale.
cd "$(dirname "$0")" || exit 1
for lang in C.UTF-8 C; do
  env -u LC_ALL -u LC_CTYPE LANG=$lang "${JANK:-jank}" run repro.jank
  echo
done
```

Actual:

```text
LANG: C.UTF-8  text: café
(seq cafe) => (\c \a \f \é)
(int (last (seq cafe))) => 233
(char 233) => \é
(int \é) => 233
(read-string (str "\"" cafe "\"")) => "café"
(read-string (str "\\" (last (seq cafe)))) => \é

LANG: C  text: café
(seq cafe) => (\c \a \f \é)
(int (last (seq cafe))) => 0
(char 233) => exception: Unfinished character: 233
(int \é) => 0
(read-string (str "\"" cafe "\"")) => error: Unterminated string.
(read-string (str "\\" (last (seq cafe)))) => error: The Unicode character literal is unfinished.
```

Expected: the C locale prints the same as `C.UTF-8`. jank strings are UTF-8
(the book: "`persistent_string` is expected to be UTF-8"), so decoding them
needn't depend on the locale.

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

- `jtl/utf8.hpp` already decodes UTF-8 without the locale, for `seq`. The
  lexer, `character::to_integer` and `jtl::to_char` could use it too. Setting
  `LC_CTYPE` to a UTF-8 locale at startup, as the Windows branch of
  `jank_init_base` does, would also work, but it would change the locale for
  the program's own C and C++ code.
- `character::to_integer` ignores `mbrtowc`'s error result, which is why the C
  locale gives 0 instead of an error.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
