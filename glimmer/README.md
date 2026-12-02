# glimmer (jank port)

A port of [glimmer](https://github.com/jolt-lang/glimmer) from
[jolt](https://github.com/jolt-lang/jolt) to [jank](https://jank-lang.org).
glimmer is a reagent-style reactive GUI toolkit: components return hiccup,
glimmer renders them to native widgets and patches the widget tree in place as
reactive state changes. See the
[introduction](https://yogthos.net/posts/2026-08-29-glimmer-ui.html) for the
idea.

This is the portable half: reactive cells, the component model and the
reconciler. It knows nothing about any toolkit; widgets come from a backend
such as [`../glimmer-qt`](../glimmer-qt) (Qt Widgets).

```clojure
(ns myapp
  (:require [glimmer.ratom :as r]
            [glimmer.core :as ui]
            [glimmer-qt.core]))            ; installs the Qt backend

(defn counter []
  (let [count (r/atom 0)]
    (fn []
      [:vbox {:spacing 12}
       [:label {:label (str "Count: " @count)}]
       [:hbox {:spacing 8}
        [:button {:label "- 1" :on-click #(swap! count dec)}]
        [:button {:label "+ 1" :on-click #(swap! count inc)}]]])))

(defn -main [& _]
  (ui/run counter :title "counter" :width 320 :height 160))
```

The API, component model, reconciliation rules and backend contract are
upstream's. Its [README](https://github.com/jolt-lang/glimmer#readme) documents
them, and the namespace docstrings here are kept from it.

```
src/glimmer/ratom.jank     reactive cells: atom, cursor, reaction, capture
src/glimmer/backend.jank   the backend seam (a map of functions)
src/glimmer/core.jank      component model, reconciler, mount/run/reload!
src/glimmer/table.jank     keyed collections with incremental views/aggregates
test/glimmer/              upstream's headless suite, on an in-memory backend
```

## Running the tests

```sh
./run-tests                                   # whole suite, ~45 s
./run-tests glimmer.ratom-test glimmer.table-test
JANK=/path/to/jank ./run-tests
```

The suite runs under jank's JIT (`jank run-main`). It needs no toolkit and no
display.

Status: 127 tests, 1139 of 1140 assertions pass. The failure is
`revealing-rows-scales-near-linearly` for `:shared` or `:parent`, depending on
the run: revealing 4000 rows one by one takes 25 to 29 times as long as 500,
against a bound of 25.
The remaining superlinear cost is jank's `sorted-map`, which copies its whole
`std::map` on every `assoc` (jank marks this TODO). The assertion is upstream's
and is left unchanged.

## What changed in the port

jank is Clojure on a C++ host. These are the differences from the jolt version
(see also jank's
[differences from Clojure](https://book.jank-lang.org/differences-from-clojure.html)):

- **Reactive cells without protocols or records.** jank has neither yet.
  Upstream's `IReactiveCell`/`IAtomicSwap` protocols and the
  `RAtom`/`Cursor`/`Reaction` records become plain maps carrying their
  implementation under `:glimmer.ratom/impl`:

  ```clojure
  {:value (fn [cell]) :reset! (fn [cell v]) :add-watch! (fn [cell w])
   :remove-watch! (fn [cell w]) :notify-watches! (fn [cell])
   :swap! (fn [cell f])}                       ; optional, atomic
  ```

  `r/-value`, `r/-reset!` etc. keep their names and dispatch through it, and
  `(r/cell impl fields)` makes a custom cell (the README's durable atom is in
  `test/glimmer/ratom_protocol_test.jank`). `r/cell?` replaces
  `(satisfies? IReactiveCell x)`. glimmer.table's `Table`, `View` and
  `Aggregate` records and its `IChanges` protocol move the same way (a
  `:listen!` entry).
- **`@` on reactive cells** works as upstream does it: the namespace rebinds
  `clojure.core/deref`, `reset!` and `swap!` with `alter-var-root`. jank looks up
  `clojure.core` vars at call time, under JIT and AOT alike. Every `@` in the
  process then pays for the check, the reconciler's own included. Measured on
  2026-12-02 under the JIT: 41 ns a call against 6 ns for jank's own `deref`.
  A re-render of 1000 keyed rows on the mock backend does 7016 derefs and takes
  51 to 54 ms, so the rebinding costs it about 0.25 ms, 0.5%: not worth giving
  the reconciler a deref of its own.
- **`(deref promise ms fallback)`** is not implemented in jank's core yet (it
  returns nil). glimmer's `deref` replaces it process-wide, so it implements the
  timeout arity itself: a promise or future is polled until realized.
- **`subseq`/`rsubseq`** are unported stubs in jank. The reconciler's placement
  index walks its sorted map with `std::map::upper_bound`/`lower_bound` through
  a short `cpp/raw` helper instead.
- **Exceptions:** jank code throws three kinds: thrown values
  (`cpp/jank.runtime.object_ref`), jank runtime errors (`cpp/jank.error_ref`)
  and C++ exceptions (`cpp/std.exception`). `(catch :default _ ...)` takes them
  all but binds nil, so it can't rethrow: upstream's
  `(catch Throwable e cleanup (throw e))` becomes a `finally` that runs the
  cleanup unless the body completed.
- **Tests:** `(thrown? Exception x)` becomes `(thrown? x)` (jank's
  clojure.test form), threads become `future`s, `java.util.Random` becomes a
  small seeded LCG, and `System/nanoTime` becomes jank's `current-time`.

## License

MIT, as upstream. Copyright (c) 2026 Dmitri Sotnikov; see `LICENSE`.
