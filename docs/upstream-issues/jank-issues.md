# jank issues related to glimmer, glimmer-qt and jank-time-tracker

Checked 2026-12-02 against all 460 issues in
[jank-lang/jank](https://github.com/jank-lang/jank/issues) (83 open): titles,
and bodies for the specific terms. Problems with no matching issue have a
draft and a reproduction in the dated directories here, to send manually
(see the last section).

## Open issues that affect this code

| Issue | Where it shows up here | When it's fixed |
|---|---|---|
| [#638](https://github.com/jank-lang/jank/issues/638) Missing jank functionality: `defprotocol`, `defrecord`, `instance?` | `glimmer.ratom` and `glimmer.table` replace upstream's protocols and records with maps of functions (`::impl`). jank-time-tracker's providers and stores are maps of functions. | Reactive cells can be real types, and the glimmer port can converge with upstream instead of staying a fork. |
| [#354](https://github.com/jank-lang/jank/issues/354) Improve sorted container performance | `glimmer.core`'s placement index is a `sorted-map`, copied whole on every `assoc`. That's the one failing assertion in glimmer's suite (`revealing-rows-scales-near-linearly`). | The perf test passes without changing glimmer. |
| [#324](https://github.com/jank-lang/jank/issues/324) Support direct linking | `glimmer.ratom` rebinds `clojure.core/deref`, `reset!` and `swap!` with `alter-var-root`, which is how `@` tracks reactive reads. The CLI already lists `-Odirect-call` as "not yet implemented". | **Risk:** direct-linked code would bypass the rebinding and reactive tracking would silently stop. Worth a comment on the issue before it lands. |
| [#1029](https://github.com/jank-lang/jank/issues/1029) Move `error_ref` into `exception_info` | Code that handles any exception needs three `catch` clauses: glimmer's `on-throw`, glimmer-qt's `guard` in `bridge.hpp`, jank-time-tracker's `failure` macro. | Two of the three kinds become one `object_ref` clause. |
| [#413](https://github.com/jank-lang/jank/issues/413) Support C++20 operator rewriting | `(cpp/!= a b)` on two `QString`s finds no overload, while `(cpp/== a b)` works (probed with Qt 6.11.2). | `!=` works on Qt's types. This concrete case could be added to the issue. |
| [#1069](https://github.com/jank-lang/jank/issues/1069) Implement `cpp/struct` | glimmer-qt's generic signal receiver (`reflect.hpp`) is a `QObject` subclass overriding `qt_metacall`, so it has to be C++. | A start: that receiver also needs inheritance and virtual overrides, which the issue leaves for later. |
| [#47](https://github.com/jank-lang/jank/issues/47) Unboxed primitive fn signatures | A jank fn can't take or return a `QWidget*`, so glimmer-qt widgets are maps around a `cpp/box`, and `ptr` is a macro. | Widget functions can take the pointer directly. |
| [#589](https://github.com/jank-lang/jank/issues/589) Add preprocessor function-style macro support | `GTK_WINDOW()` and the like need a `cpp/raw` helper (`gtk-test`). | GTK's cast macros work from jank. |
| [#1198](https://github.com/jank-lang/jank/issues/1198) AOT: `cpp/raw` conversion traits missing in some translation units, [#1209](https://github.com/jank-lang/jank/issues/1209) "Failed to materialize symbols" with `cpp/raw` | Why glimmer-qt keeps C++ shared between namespaces in headers (`bridge.hpp`, `reflect.hpp`, `automation.hpp`), not in `cpp/raw`. | `cpp/raw` becomes an option for shared C++. |
| [#1208](https://github.com/jank-lang/jank/issues/1208) Arithmetic inconsistencies (overflow) | jank-time-tracker does its calendar maths in C++, since products of 32-bit-sized operands overflow. | That code can move to jank. |
| [#1186](https://github.com/jank-lang/jank/issues/1186) Unqualified C function call resolves to a same-named local, failing codegen | jank-time-tracker's `config/getenv` calls C's `getenv` through a helper named `env-value`. `cpp/std.getenv` doesn't avoid it: global functions are generated unqualified, also through `std::`. A comment with that is drafted here (see the last section). | `getenv` can call `cpp/getenv` directly. |
| [#635](https://github.com/jank-lang/jank/issues/635) Pending port (includes `promise`, `sorted-map-by`, `with-out-str`) | glimmer implements `(deref promise ms fallback)` itself, by polling. | |
| [#854](https://github.com/jank-lang/jank/issues/854) JIT-compiled headers and thread_local destructors may segfault on exit | Related to the teardown race drafted here, by a different mechanism (exit handlers, not `llvm_shutdown`). | |
| [#1184](https://github.com/jank-lang/jank/issues/1184), [#1180](https://github.com/jank-lang/jank/issues/1180) nREPL crashes on macOS | Not hit (Linux only so far). Matters if `gui-dev` is used on macOS. | |

## Closed issues worth knowing

- [#947](https://github.com/jank-lang/jank/issues/947) Segfault when redefining a running loop's function together with its callee over nREPL: fixed. It's the live-editing case `gui-dev` relies on, with the Qt loop running.
- [#1022](https://github.com/jank-lang/jank/issues/1022) Two nREPL clients evaluating at once crash the server, and [#1169](https://github.com/jank-lang/jank/issues/1169) an nREPL request that throws stops its connection: both fixed.
- [#582](https://github.com/jank-lang/jank/issues/582) ODR violation for `cpp/raw` functions during AOT, [#1059](https://github.com/jank-lang/jank/issues/1059) `cpp/raw` statics duplicated per jank fn, [#1201](https://github.com/jank-lang/jank/issues/1201) single translation unit under the JIT, several under AOT: the background for keeping C++ in headers.
- [#531](https://github.com/jank-lang/jank/issues/531) Calling member function templates with explicit type parameters: fixed for members only. Free function templates are drafted here.
- [#482](https://github.com/jank-lang/jank/issues/482) `cpp/cast` from `void*` to `char*`: fixed. Base-to-derived downcasts are drafted here.
- [#1058](https://github.com/jank-lang/jank/issues/1058) `recur` assigned loop slots without temporaries: fixed.
- [#277](https://github.com/jank-lang/jank/issues/277) A non-ASCII string literal fails to lex: fixed for UTF-8 locales. Under the C locale it fails the same way (drafted here, `utf8-locale`).
- [#1023](https://github.com/jank-lang/jank/issues/1023) A literal's array type in generated C++ (an `if` returning two literals): fixed. Passing a literal to a `const char (&)[N]` parameter is drafted here.

## Not filed

`flush`, `newline`, `load-file`, `load-string`, `subseq`/`rsubseq` and the
timeout arity of `deref` are `TODO`s in jank's `clojure.core`. A maintainer
comment on #638 says GitHub issues aren't meant to track `clojure.core`
parity; the `TODO`s do. The workarounds here: glimmer polls for a timed `deref`, and walks its
sorted map with `std::map` bounds through `cpp/raw` instead of `subseq`. With
jank-time-tracker's REPL, `brepl < file.jank` replaces `brepl -f`, which needs
`load-file`.

Also checked on 2026-12-02 and not filed, because jank behaves as intended:

- **`format` takes `std::format`'s syntax** (`{:02}`, not `%02d`); a `%`
  pattern comes back unchanged. Its docstring says "Formats a string using
  std::format", and jank's own `jank.perf` uses `{}` patterns. The book's
  "Differences from Clojure" page doesn't list it, which would be a one-line
  change there.
- **`QPalette::setColor` found no matching overload.** The probe called it on
  `(.palette w)`, which is a `const QPalette &`. A copy,
  `(cpp/QPalette. (.palette w))`, takes it. It works from jank with enum
  arguments and temporaries.

## Overlap with jankifier's repros

Checked 2026-12-03 against pfeodrippe/jankifier's
[`specs/repros.md`](https://github.com/pfeodrippe/jankifier/blob/cda0b7efb27088c2fe8ab71091d92981e2df2fc9/specs/repros.md)
(at `cda0b7e`). Each draft below links the matching entry in its header.

- Same finding: `nrepl-output-capture` = N4 and N5 (under "Corrupts data"); `string-nth-bytes` = LV65 (with LV66 related).
- Related: `utf8-locale` ~ LU82 (`#inst` locale), `jit-teardown-race` ~ S1 (crash at exit), `catch-default-binds-nil` ~ LV7 (`error_ref` not catchable as an object).
- Not there: the other drafts, including both GC ones from 2026-12-03.

None of the matches is marked reported there.

## Drafts to send manually

None of these has been posted, and none is posted from here. To send one, open
an issue at [jank-lang/jank](https://github.com/jank-lang/jank/issues/new)
with the title and the text under "Issue draft" in its README, and attach or
paste its reproduction. For the comment, post the text under "Comment draft"
on the issue. Then put the issue's number in the Sent column.

New issues (no existing issue matches):

| Directory | Proposed title | Sent |
|---|---|---|
| [`2026-12-02-jank-jit-teardown-race`](2026-12-02-jank-jit-teardown-race/) | Process exit destroys the JIT while another thread is still using it (SIGSEGV) | not yet |
| [`2026-12-02-jank-loop-without-exit`](2026-12-02-jank-loop-without-exit/) | A `loop` that always recurs fails to compile: `'break' statement not in loop or switch statement` | not yet |
| [`2026-12-02-jank-cpp-cast-downcast`](2026-12-02-jank-cpp-cast-downcast/) | `cpp/cast` rejects conversions that `static_cast` allows: base-to-derived pointers, integers to enums, scoped enums to integers | not yet |
| [`2026-12-02-jank-explicit-function-template-args`](2026-12-02-jank-explicit-function-template-args/) | No way to call a free function template with explicit template arguments | not yet |
| [`2026-12-02-jank-member-call-static-overload`](2026-12-02-jank-member-call-static-overload/) | Member call `(.f x y)` is ambiguous when the class also has a static `f(a, b)` | not yet |
| [`2026-12-02-jank-catch-default-binds-nil`](2026-12-02-jank-catch-default-binds-nil/) | `(catch :default e ...)` binds `e` to nil, so the exception can't be inspected or rethrown | not yet |
| [`2026-12-02-jank-nrepl-output-capture`](2026-12-02-jank-nrepl-output-capture/) | nREPL output capture redirects the whole process's stdout and stderr, taking other threads' output | not yet |
| [`2026-12-02-jank-module-cache-freshness`](2026-12-02-jank-module-cache-freshness/) | The compiled-module cache is reused after a header the module `:include`s changes | not yet |
| [`2026-12-02-jank-nrepl-syntax-quote-splice`](2026-12-02-jank-nrepl-syntax-quote-splice/) | Over nREPL, a `defmacro` whose syntax-quote uses `~@` fails: "`clojure.core/concat*` is private" | not yet |
| [`2026-12-02-jank-utf8-locale`](2026-12-02-jank-utf8-locale/) | Non-ASCII characters depend on the process locale: under `LANG=C`, `(char 233)` throws, `int` gives 0 and the reader rejects UTF-8 | not yet |
| [`2026-12-02-jank-string-nth-bytes`](2026-12-02-jank-string-nth-bytes/) | `nth` on a string returns one byte of a multi-byte character, which `int` converts to 0 | not yet |
| [`2026-12-02-jank-string-literal-array-param`](2026-12-02-jank-string-literal-array-param/) | A string literal passed to a `const char (&)[N]` parameter fails to compile: the generated C++ passes a `const char *` | not yet |
| [`2026-12-02-jank-struct-hidden-by-function`](2026-12-02-jank-struct-hidden-by-function/) | A C struct named like a function (`struct stat`, `struct sigaction`) can't be used from jank | not yet |
| [`2026-12-02-jank-aot-unbox-after-let`](2026-12-02-jank-aot-unbox-after-let/) | An `-O2` AOT build fails to compile a fn that unboxes inside a `let` and again after it: "use of undeclared identifier" | not yet |
| [`2026-12-02-jank-member-template-default-args`](2026-12-02-jank-member-template-default-args/) | A member function template called with explicit template arguments ignores its default arguments | not yet |
| [`2026-12-02-jank-vector-of-native-locals`](2026-12-02-jank-vector-of-native-locals/) | Native locals bound with `(cpp/cast cpp/int 0)` and written through a pointer keep their initial value in a vector literal | not yet |
| [`2026-12-02-jank-aot-var-metadata-size`](2026-12-02-jank-aot-var-metadata-size/) | AOT: realized Var metadata keeps reader `:jank/source` maps on every nested form, doubling clojure.core's reachable heap | not yet |
| [`2026-12-03-jank-thrown-value-gc-root`](2026-12-03-jank-thrown-value-gc-root/) | A caught value can be collected while its handler is still using it: C++ exception storage is not a GC root | not yet |
| [`2026-12-03-jank-gc-objects-leak-native-memory`](2026-12-03-jank-gc-objects-leak-native-memory/) | `ex-info`, `re-pattern` and `re-matcher` leak native memory: collected objects never run their destructors | not yet |

A comment on an existing issue, with its reproduction:

| Directory | Issue | Sent |
|---|---|---|
| [`2026-12-02-jank-1186-global-function-comment`](2026-12-02-jank-1186-global-function-comment/) | [#1186](https://github.com/jank-lang/jank/issues/1186): global C functions are generated unqualified, also through `std::`, so qualifying the call doesn't help | not yet |

Not drafted: the additions suggested for [#413](https://github.com/jank-lang/jank/issues/413)
and [#324](https://github.com/jank-lang/jank/issues/324) in the first table.

Each was reproduced on 2026-12-02 with jank built from `main` at `15a4be9`
(2026-11-27), clang and LLVM 23.1.0, Fedora 44 x86_64.
