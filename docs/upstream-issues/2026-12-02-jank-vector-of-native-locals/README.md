# Native locals bound with `(cpp/cast cpp/int 0)` and written through a pointer keep their initial value in a vector literal

Status: found 2026-12-02 porting glimmer-qt's test automation to jank; not
reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02 (out parameter, vector, native, constant).

Local context: glimmer-qt's `automation/cell` reads a grid cell with
`QGridLayout::getItemPosition(index, &row, &column, &rowSpan, &columnSpan)`
and returned `[0 0 0 0]` until its locals were bound with `(cpp/int 0)`.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** Native locals bound with `(cpp/cast cpp/int 0)` and written through a pointer keep their initial value in a vector literal

## Description

Locals bound with `(cpp/cast cpp/int 0)` and then written through
`(cpp/& local)`, the usual way to call a C or C++ function with out
parameters, read back correctly on their own. In a vector literal, they give
their initial value instead. Bound with `(cpp/int 0)`, the same locals give
the written values in the vector too.

## Reproduction steps

`repro.jank`:

```clojure
;; Locals bound with (cpp/cast cpp/int 0), written through pointers, then put
;; in a vector: the vector holds 0s. Returned alone, a local has the written
;; value, and locals bound with (cpp/int 0) work in the vector too.
(ns repro)

(cpp/raw "inline void set2(int * const a, int * const b) { *a = 5; *b = 7; }")

(defn cast-locals-in-a-vector []
  (let [a (cpp/cast cpp/int 0)
        b (cpp/cast cpp/int 0)]
    (cpp/set2 (cpp/& a) (cpp/& b))
    [a b]))

(defn cast-local-alone []
  (let [a (cpp/cast cpp/int 0)
        b (cpp/cast cpp/int 0)]
    (cpp/set2 (cpp/& a) (cpp/& b))
    a))

(defn constructed-locals-in-a-vector []
  (let [a (cpp/int 0)
        b (cpp/int 0)]
    (cpp/set2 (cpp/& a) (cpp/& b))
    [a b]))

(println "(cpp/cast cpp/int 0) locals in a vector:" (cast-locals-in-a-vector))
(println "(cpp/cast cpp/int 0) local alone:" (cast-local-alone))
(println "(cpp/int 0) locals in a vector:" (constructed-locals-in-a-vector))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# Env: JANK (default: jank).
cd "$(dirname "$0")" && exec "${JANK:-jank}" run repro.jank
```

Actual:

```text
(cpp/cast cpp/int 0) locals in a vector: [0 0]
(cpp/cast cpp/int 0) local alone: 5
(cpp/int 0) locals in a vector: [5 7]
```

Expected: `[5 7]` on the first line, as on the third.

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

It looks as if a cast of a literal is treated as a constant, so a vector
whose elements are such locals is built from the constants, not the locals.
That's a guess from the behaviour; the generated code wasn't inspected.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
