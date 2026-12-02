# AOT: realized Var metadata keeps the reader's source positions on every nested form

Status: found 2026-12-02 while profiling GC pauses in
[`jank-flappy-wasm`](../../../jank-flappy-wasm/); not reported yet.
Upstream: [jank-lang/jank issues](https://github.com/jank-lang/jank/issues).
Duplicate check: searched issues for `lazy_meta`, `jank/source meta`,
`ns-publics`, `metadata memory` and `static runtime meta`. Closest are
[#812](https://github.com/jank-lang/jank/issues/812) (static runtime, closed),
[#814](https://github.com/jank-lang/jank/issues/814) (qualify `lazy_meta` with
its namespace, closed) and [#98](https://github.com/jank-lang/jank/issues/98)
(optimization epic, open). None covers this.

Run `./run.sh`, with `JANK=/path/to/jank` if `jank` isn't on `PATH`. It runs
[`src/repro/main.jank`](src/repro/main.jank) under the JIT (`run-main`), then
builds and runs it AOT (`compile`).

---

## Issue draft

**Title:** AOT: realized Var metadata keeps reader `:jank/source` maps on every nested form, doubling clojure.core's reachable heap

In an AOT-compiled program, each Var's metadata is stored as source text
(`with_lazy_meta("{...}")` in `cpp_processor.cpp`). On first `(meta v)`,
`lazy_meta::get` calls `_jank_eval_str`, and in the static runtime
(`api_static.cpp`) that is just `forcefully_read_string`. The reader attaches a
`:jank/source` map to every list, vector, map and symbol it reads. So the realized
metadata keeps source positions *within the metadata string*:
- on the metadata map itself
- on every `:arglists` vector and each symbol in it
- on each form inside `:inline`

These positions point at nothing useful: `:file` is nil and offsets start at 0.

The JIT path evaluates the same metadata, and that path runs the analyzer's
`strip_source_meta` pass. Under the JIT the map itself carries no metadata and
`:arglists` is unquoted.

Every `refer` (so every `ns` form) calls `ns-publics`, which reads
`(:private (meta v))` on all of clojure.core's public Vars. So a program pays the
full cost as soon as it loads its first namespace.

### Reproduction

[`src/repro/main.jank`](src/repro/main.jank) prints the shape of
`(meta #'map)`. It also measures the bytes of reachable GC objects (via
`GC_enumerate_reachable_objects_inner`) in three states:

1. as realized
2. after rebuilding every clojure.core Var's metadata with the same values but no
   metadata on the nested forms
3. with only `:dynamic`, `:private` and `:macro` kept

```text
JIT:
(:arglists (meta #'map)): ([f] [f coll] [f c1 c2] [f c1 c2 c3] [f c1 c2 c3 & colls])
(meta (meta #'map)): nil
meta of the first symbol in those arglists: {:jank/source {:module "clojure.core", :file "nil", :start {:offset 213, :line 1, :col 214}, :end {:offset 214, :line 1, :col 215}}}
clojure.core vars: 682 | forms in their metadata: 30478 | forms carrying metadata: 2639
reachable KiB: realized 5270 | metadata on nested forms removed 3104 | metadata removed 935
AOT:
(:arglists (meta #'map)): (quote ([f] [f coll] [f c1 c2] [f c1 c2 c3] [f c1 c2 c3 & colls]))
(meta (meta #'map)): {:jank/source {:module "clojure.core", :file "nil", :start {:offset 0, :line 1, :col 1}, :end {:offset 661, :line 1, :col 662}}}
meta of the first symbol in those arglists: {:jank/source {:module "clojure.core", :file "nil", :start {:offset 205, :line 1, :col 206}, :end {:offset 210, :line 1, :col 211}}}
clojure.core vars: 682 | forms in their metadata: 33021 | forms carrying metadata: 8570
reachable KiB: realized 11259 | metadata on nested forms removed 3990 | metadata removed 715
```

In the AOT binary:
- **8,570 forms** in clojure.core's Var metadata carry a reader `:jank/source`
  map, versus 2,639 under the JIT.
- Removing those maps takes clojure.core's reachable heap from **11.0 MiB to
  3.9 MiB**, with the same metadata values.
- The reader positions are about two-thirds of the reachable heap of a program
  that does nothing.

Two smaller differences show up in the same output:
- `:arglists` is `(quote (...))` instead of the list, because the quote is read,
  not evaluated.
- `:inline` is a `(fn* ...)` form instead of a function.

The JIT's 2,639 also look like reader positions that its pass didn't reach.
Stripping them takes its reachable heap from 5.1 to 3.0 MiB.

### Why it matters

The reachable heap is what a full mark has to trace. In a wasm64 build of
jank's own `example/gui/flappy-bird`, removing the bulkiest metadata keys after
load (a cruder cut than the fix proposed below) changed the collection between
frames as follows:

| | live after GC | GC pause, avg / max | worst frame + GC |
|---|---|---|---|
| as realized | 27 MB | 13–14 / 16 ms | 17–20 ms |
| `:jank/source`, `:arglists`, `:inline`, `:inline-arities`, `:doc` removed | 15 MB | 7 / 9 ms | 11–12 ms |

The build uses the static runtime, BDWGC and safe-point collection, measured in
headless Chromium. Without the change, a 60 Hz frame budget is exceeded
occasionally; with it, never.

### Possible fixes

- Strip `:jank/source` from nested forms when realizing static `lazy_meta`.
  This is the runtime equivalent of `analyze/pass/strip_source_meta.cpp`, whose
  comment already notes "Vars are not currently stripped of their meta, but they
  could be."
- Or strip the forms at codegen, before `to_code_string()` in
  `gen(ir::inst::def_ref)`.
- Or read with a reader option that doesn't attach source positions. The
  `:jank/source` of the Var itself, i.e. the top-level key, is still useful for
  errors.
- Separately: `ns-publics` only needs `:private`. If that were emitted
  eagerly, as `set_dynamic` already is, `refer` wouldn't realize every Var's
  metadata.

Tested with jank `main` at `15a4be9` (2026-11-27), Fedora 44 x86_64.
