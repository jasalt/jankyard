# The compiled-module cache is reused after a header the module `:include`s changes

Status: found 2026-12-02 while porting glimmer-qt to jank; not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: no match among the 460 jank issues (83 open), searched by
title and body on 2026-12-02. Related, closed: [#350](https://github.com/jank-lang/jank/issues/350) (compile runtime PCHs into the user cache dir), [#1201](https://github.com/jank-lang/jank/issues/1201) (single TU in JIT vs AOT).

Local context: glimmer-qt's and jank-time-tracker's build scripts delete `target/_cache` whenever any `.hpp` is newer than it, because a changed header otherwise goes unnoticed.

Everything needed is in this directory. Run `./run.sh`, with `JANK=/path/to/jank`
if `jank` isn't on `PATH`.

---

## Issue draft

**Title:** The compiled-module cache is reused after a header the module `:include`s changes

## Description

`run` and `run-main` load a module's cached object file from
`target/_cache/<binary version>/` when it is at least as new as the module's
`.jank` source. That comparison ignores the headers the module includes with
`(:include ...)`. After a header changes, the cached object file, compiled
against the old header, stays in use until the `.jank` file itself is touched.

The check is in `loader::find` in
`compiler+runtime/src/cpp/jank/runtime/module/loader_dynamic.cpp`:
`get_mod_time(c_entry) >= source_entry.unwrap().last_modified_at()`.

## Reproduction steps

`src/repro/core.jank` includes `src/answer.hpp`, which `run.sh` writes.

`src/repro/core.jank`:

```clojure
(ns repro.core
  (:include "answer.hpp"))

(defn -main [& _]
  (println "answer:" (cpp/answer)))
```

`run.sh`:

```sh
#!/usr/bin/env bash
# The compiled-module cache (target/_cache): run-main never writes it, and a
# cached module stays in use after a header it includes changes.
# Env: JANK (default: jank).
cd "$(dirname "$0")"
JANK=${JANK:-jank}
run_jank() { "$JANK" -I src --module-path src "$@"; }
answer() { printf '#pragma once\ninline int answer() { return %s; }\n' "$1" > src/answer.hpp; }

rm -rf target
answer 1
echo "1. run-main: does it write the cache?"
run_jank run-main repro.core
echo "   object files in target/: $(find target -name '*.o' 2>/dev/null | wc -l)"

echo "2. compile-module, then run-main: the cached module is used"
run_jank compile-module repro.core > /dev/null
echo "   object files in target/: $(find target -name '*.o' 2>/dev/null | wc -l)"
run_jank run-main repro.core

echo "3. change only the header to return 2, then run-main"
sleep 1
answer 2
run_jank run-main repro.core
echo "   (expected 2: the cache entry predates answer.hpp)"

echo "4. touch the .jank source, then run-main: now the header change is seen"
sleep 1
touch src/repro/core.jank
run_jank run-main repro.core
```

Actual:

```text
1. run-main: does it write the cache?
answer: 1
   object files in target/: 0
2. compile-module, then run-main: the cached module is used
   object files in target/: 1
answer: 1
3. change only the header to return 2, then run-main
answer: 1
   (expected 2: the cache entry predates answer.hpp)
4. touch the .jank source, then run-main: now the header change is seen
answer: 2
```

Expected: step 3 prints `answer: 2`: a cached module isn't used when a header it includes is newer.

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

Step 1 shows a related point: `run` and `run-main` never write the cache.
Only `compile` and `compile-module` do (`write_module` runs when
`*compile-files*` is true). For an app under development with the JIT, every
changed module is compiled again on each start. With our Qt app's
dependencies that took about 2.5 minutes to the nREPL port, against about 15
seconds once an AOT build had filled the cache. If writing the cache from the
JIT isn't intended, documenting `compile-module` as the way to fill it would
help.

## I acknowledge that
- [ ] I have searched the jank repository (both open and closed Issues) and confirm this is not a duplicate of an existing issue.
- [ ] I have checked the "Preview" tab on all text fields to ensure that everything looks right, and have wrapped all configuration and code in code blocks with a group of three backticks (` ``` `) on separate lines.
