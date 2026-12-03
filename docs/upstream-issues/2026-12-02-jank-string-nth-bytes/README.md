# `nth` on a string returns one byte of a multi-byte character, which `int` converts to 0

Status: found 2026-12-02 while porting jank-time-tracker's URL escaping to
jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (`nth`, `count`, string, bytes, UTF-8, Unicode).
Related, closed: [#277](https://github.com/jank-lang/jank/issues/277),
[#422](https://github.com/jank-lang/jank/issues/422) (reading non-ASCII text).
Same finding in jankifier's repros: [LV65](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L1939) (`nth` of a string returns one byte). Related there: [LV66](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md?plain=1#L1948) (`get` and `contains?` on a string index bytes). Neither reported there.

Local context: jank-time-tracker's `http/escape` walks a string's bytes through
a `std::string`, because `(int (nth s i))` gave 0 for every byte of a
non-ASCII character.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** `nth` on a string returns one byte of a multi-byte character, which `int` converts to 0

## Description

`count` and `nth` on a jank string work on its UTF-8 bytes, while `seq`
yields characters. For `"café"` (5 bytes), `count` is 5 and
`(count (seq s))` is 4. `(nth s 3)` is a character holding only the first
byte of `é`: it isn't equal to `é`, and `int` converts it to 0, as it does the
byte after it. In Clojure, `count` is 4, `(nth s 3)` is `\é` and
`(int (nth s 3))` is 233.

So code that walks a string by index, `(nth s i)` for each `i` below
`(count s)`, gets characters it can't use and a silent 0 for each of their
bytes. The book's "Differences from Clojure" page says strings are UTF-8, but
not that `count` and `nth` count bytes.

## Reproduction steps

`repro.jank` is ASCII only: the string comes from C++.

```clojure
;; count and nth on a string work on UTF-8 bytes, while seq yields characters.
;; This file is ASCII only: "cafe" with an e acute comes from C++ as UTF-8.
(ns repro)

(cpp/raw "inline char const *cafe() { return \"caf\\xc3\\xa9\"; }")
(def cafe (str (cpp/cafe)))

(doseq [form ['(count cafe)
              '(count (seq cafe))
              '(mapv int (seq cafe))
              '(mapv (fn [i] (int (nth cafe i))) (range (count cafe)))
              '(= (nth cafe 3) (last (seq cafe)))]]
  (println (pr-str form) "=>" (pr-str (eval form))))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
```

Actual:

```text
(count cafe) => 5
(count (seq cafe)) => 4
(mapv int (seq cafe)) => [99 97 102 233]
(mapv (fn [i] (int (nth cafe i))) (range (count cafe))) => [99 97 102 0 0]
(= (nth cafe 3) (last (seq cafe))) => false
```

Expected, one of:

- `count` and `nth` work on characters, as `seq` does and as in Clojure: `4`,
  `4`, `[99 97 102 233]`, `[99 97 102 233]`, `true`.
- If byte indexing is intended: `(int (nth s i))` gives the byte's value (195
  and 169 here) or throws, rather than 0, and the book says that `count`,
  `nth` and `subs` count bytes.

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

`persistent_string::nth` boxes `data[i]`, a single byte, as a `character`.
`character::to_integer` decodes the character with `std::mbrtowc`, ignores its
error result for an incomplete sequence, and returns 0. That conversion also
depends on the process locale, which is drafted separately
(`2026-12-02-jank-utf8-locale`).

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
