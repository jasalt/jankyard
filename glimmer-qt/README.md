# glimmer-qt (jank port)

A Qt backend for [glimmer](../glimmer) in [jank](https://jank-lang.org),
after [glimmer-qt](https://github.com/jolt-lang/glimmer-qt) for jolt.
Require `glimmer-qt.core` and `glimmer.core/run` opens a Qt window:

```clojure
(ns my-app
  (:require [glimmer.core :as ui]
            [glimmer.ratom :as r]
            [glimmer-qt.core]))

(defn counter []
  (let [count (r/atom 0)]
    (fn []
      [:vbox {:spacing 12 :padding 24}
       [:label {:label (str "Count: " @count) :font-size 24}]
       [:button {:label "+ 1" :on-click #(swap! count inc)}]])))

(defn -main [& _]
  (ui/run counter :title "Counter" :width 360 :height 180))
```

## A different design from upstream

Upstream glimmer-qt is a Qt Quick backend. A 1,400-line C++ bridge library
(QML components, built with qmake) exports a C ABI of opaque handles, and jolt
calls it through FFI.

jank calls C++ directly, so this port drops the bridge and talks to **Qt
Widgets** from jank, much as
[glimmer-gtk](https://yogthos.net/posts/2026-08-29-glimmer-ui.html) wraps GTK4
in a few hundred lines. It also deviates from upstream where jank allows
something better: **every tag is built on Qt's meta-objects**. A widget class
lists its properties and signals at runtime, so a tag's props are property
writes by name and its events are signal connections by name, through one
generic receiver (`reflect.hpp`). No widget has C++ of its own. What's left in
C++ is what jank can't express directly:

- plain (non-GC) `new` for objects Qt owns, and the list of classes that can
  be constructed by name,
- the generic signal receiver,
- catching jank exceptions before they unwind through Qt's event loop,
- taking a row out of a form, which frees Qt's layout items.

Everything else is jank, so all widget behaviour can be redefined at a REPL.

The curated tags' names and event signatures follow upstream's, for the
widgets there are. Upstream also has tray icons, services, media, multiple windows,
pointer areas, image/text-area/scroll widgets and QML extensions. Those are not
ported.

```
src/glimmer_qt/core.jank        the backend map, event loop, later!, quit!, :on-error
src/glimmer_qt/widget.jank      tags: the registry, curated and :qt/ tags; event dispatch
src/glimmer_qt/reflect.jank     tag specs read from Qt's meta-objects
src/glimmer_qt/reflect.hpp      its C++ half: classes by name, properties, signals
src/glimmer_qt/bridge.hpp       the rest of the C++ (included by the jank namespaces)
src/glimmer_qt/automation.jank  find by :id, click, type, read text, screenshot: for tests
src/glimmer_qt/automation.hpp   its C++ half
examples/glimmer_qt/            counter and hello (from upstream), todo
test/glimmer_qt/smoke_test.jank drives all three examples in a real event loop
```

## Widgets

| Tag | Props | Events |
|---|---|---|
| `:vbox`, `:hbox` | `:spacing` `:padding` | |
| `:scroll` | `:spacing` `:padding` (children stack at the top, scrolling) | |
| `:group` | `:title` `:spacing` `:padding` (a group box around a vertical box) | |
| `:tabs` | `:current-index` (children are pages, labelled by their `:tab-label`) | |
| `:stack` | `:current-index` (shows one child at a time) | |
| `:splitter` | `:orientation` (`:horizontal`, `:vertical`) | |
| `:grid` | `:spacing` `:padding` (children go in the cell their `:row` and `:column` give) | |
| `:form` | `:spacing` `:padding` (children are fields, labelled by their `:form-label`) | |
| `:label` | `:label` `:wrap` | |
| `:button` | `:label` `:highlighted` | `:on-click` () |
| `:entry` | `:text` `:placeholder` | `:on-change` (text), `:on-activate` () |
| `:check` | `:label` `:checked` | `:on-toggle` (checked?) |
| `:slider` | `:min` `:max` `:value` | `:on-change` (value) |
| `:progress` | `:min` `:max` `:value` | |
| `:combo` | `:items` (labels) `:selected` (index) | `:on-select` (index) |
| `:spacer` | | |

Every tag also takes `:id` (Qt's objectName), `:tooltip`, `:sensitive`,
`:visible`, `:min-width`, `:min-height`, `:hexpand`, `:vexpand`, `:font-size`,
`:font-weight`, `:color` and `:style` (a Qt style sheet, e.g.
`"background: #222; border-radius: 6px"`), and where it goes in its container:
`:tab-label`, `:form-label`, `:row`, `:column`, `:row-span` and
`:column-span`. And every tag takes its class's
properties and signals too (see `:qt/` tags below): `[:entry {:max-length 3
:on-text-changed f}]`, `[:button {:label "OK" :flat true}]`. An unknown tag,
prop or event throws. A prop a render drops goes back to its class's default;
`:hexpand`/`:vexpand` false and dropped font props restore what the widget had
before.

Behaviour:

- **Values set by a render never re-enter a handler.** Every programmatic write
  runs under a `QSignalBlocker`, so the setter-fires-signal loop that the GTK
  backend has to suppress by hand can't happen.
- **Handlers can change on any render.** An event is connected the first time
  a render gives it a handler, and calls whatever handler the latest render
  gave, so `:on-click (when ok? f)` works.
- **Qt holds no jank objects.** A signal connection keeps only its widget's id
  and event name, and calls `glimmer-qt.widget/dispatch!`; work queued with
  `later!` keeps a job id. The handlers live in a jank map until Qt deletes the
  widget (children included), so the GC never frees something Qt will call,
  and a REPL redefinition of `dispatch!` applies at once.
- **Range props apply together.** A slider's or progress bar's `:min`, `:max`
  and `:value` are set in that order, all three whenever one changes, so the
  order in the props map doesn't matter and a value a narrower range clamped
  comes back when the range widens.
- **Controlled values compare old with new props.** An entry's `:text` is set
  only when the prop changes, and only when it differs from what the entry
  shows, so a re-render never clobbers typing or moves the cursor.
- **Adding widgets.** `glimmer-qt.widget/curate` makes a tag from a Qt class
  with names of its own on top, and `register!` adds it, also from a running
  REPL. This is how `:slider` is made:

  ```clojure
  (w/register! :slider
    (w/curate "QSlider" {:ctor horizontal-slider            ; optional
                         :props {:min :minimum :max :maximum} ; a property, or [setter default]
                         :together [:min :max :value]
                         :events {:on-change ["valueChanged" 1]}})) ; signal, arguments passed
  ```

  A spec can also be written out in full:

  ```clojure
  {:ctor #(cpp/box (make-it))
   :props {:k [(fn [w v] ...) default]}
   :events {:on-x (fn [w event] ...)}
   :container? bool}
  ```

  `(w/ptr w)` gives a widget's `QWidget*`. An event's fn connects the signal
  once: `(glimmer-qt.reflect/connector "signalName" nargs)`, or C++ that calls
  `glimmer_qt::dispatch(wid, event, args...)` with `(:wid w)`, `(name event)`
  and the boxed arguments.
- **Containers bring their own child operations.** A spec's `:children` is
  `{:append :remove :replace :reorder}`, functions of the parent and child
  widget maps. `w/box-children` serves a widget with a `QBoxLayout`
  (`:container? true` is short for it), and `w/indexed-children` makes the four
  from a container's index, insert and move, as `:tabs`, `:stack`,
  `:splitter` and `:form` are made. A removed child leaves its container at
  once. A stack or tabs keeps showing the page `:current-index` gives as pages
  come, go and move.

`ui/run` options: `:title`, `:width`, `:height`, `:on-ready` (a thunk run on the
GUI thread once the window shows), `:auto-quit-ms` and `:on-error`. The app
quits when its window closes. A handler or `later!` work that throws ends the
run, which rethrows it; with `:on-error` (a fn of the exception, e.g.
`glimmer-qt.core/print-error`) the run passes it there and keeps going, which
is what a REPL session wants. `glimmer-qt.core/later!` runs work on the GUI thread; with no
delay it is safe from any thread, which is what glimmer uses to move re-renders
there. Work belongs to the running app: closing the window cancels what is
still queued, and scheduling with no app running throws.

## Any widget class: `:qt/` tags

Each widget class listed in `reflect.hpp` is a tag under its own name, read
from Qt's meta-objects: writable `Q_PROPERTY`s are props, signals are events,
both in kebab case.

```clojure
[:qt/QSpinBox {:maximum 90 :value @minutes :suffix " min"
               :on-value-changed #(reset! minutes %)}]
[:qt/QDial {:maximum 90 :value @minutes :notches-visible true}]
[:qt/QLCDNumber {:digit-count 3 :segment-style :flat :value @minutes}]
[:qt/QDateEdit {:calendar-popup true :date "2026-12-02"}]
```

Booleans, numbers and strings pass as they are, an enum as a keyword
(`:horizontal`), flags as a set of them, dates, times and URLs as strings.
A handler gets the signal's arguments: numbers, booleans and strings as they
are, anything else as its string. A dropped prop goes back to the class's
default, and render writes don't re-enter handlers. The tags take the common
props too (`:id`, `:style`, ...). `:qt/QTabWidget`, `:qt/QStackedWidget` and
`:qt/QSplitter` hold children as `:tabs`, `:stack` and `:splitter` do; the
other classes are leaves. A class needs a line in `reflect.hpp`, since Qt
can't construct a widget from its name.

## Build and run

Needs jank with working AOT and Qt 6 Widgets development files
(Fedora: `sudo dnf install qt6-qtbase-devel`). Tested with Qt 6.11.2.
glimmer is expected at `../glimmer` (override with `GLIMMER=`).

```sh
./run counter          # or hello, todo: builds into target/ when sources changed
./run-tests            # builds the smoke test and drives every example headless
./build.sh todo        # just build target/todo
JANK=/path/to/jank OPT=3 ./build.sh counter
```

Apps are compiled ahead of time; a build takes about 30 to 45 s. `run-tests`
uses `QT_QPA_PLATFORM=offscreen` unless the variable is already set:

```sh
DISPLAY=:99 QT_QPA_PLATFORM=xcb ./run-tests     # e.g. under Xvfb
```

Status: 117 of 117 smoke assertions pass on `offscreen`, AOT-built against the
system Qt and under the JIT with devenv's Qt. Besides the examples, the smoke
test covers handlers that come and go, range props, prop resets, failed
creation, exceptions from handlers with and without `:on-error`, curated tags
taking their class's properties and signals, handlers after a collection and
after their container is removed, tabs, splitters, stacks, forms, grids and
group boxes under keyed reorders, replacements and removals, spacing and
padding, `:qt/` tags, scheduling across runs, style sheets, combos, scrolling
lists and typing mid-text.
The counter idles at about 66 MB RSS (13 MB binary).

### Nix-built jank on a non-Nix distro

A Nix jank runs on Nix glibc, which is older than the glibc the system Qt was
built against. When `jank` resolves into `/nix/store`, `build.sh` handles both
consequences:

- **Compiling.** `jank compile` loads each module into its own JIT, which must
  `dlopen` Qt. So the compiler runs from a copy in `target/jank-sys/`. The copy
  is patched with `patchelf` to use the system loader, with `/usr/lib64` first
  in its RUNPATH, and placed next to a `lib` link so it still finds its
  resources.
- **Linking.** The app is linked with `-Wl,--allow-shlib-undefined` and the
  system dynamic loader, so it runs on the system glibc, libstdc++ and Qt.

## jank interop notes

As of this jank version:

- A jank fn can't take or return a native pointer, so widgets are maps around a
  `cpp/box`, and `ptr` is a macro that unboxes in place.
- `cpp/cast` and `cpp/unsafe-cast` refuse downcasts (`QWidget*` to
  `QLabel*`), and jank can't give `qobject_cast` its template argument. A
  member template can take one, though: `qobject-cast` in `widget.jank` is
  `QVariant::value<T *>()` on `QVariant::fromValue(p)`, which checks the class
  as `qobject_cast` does. Static members can't be called through an instance:
  use `(cpp/QCoreApplication.quit)`.
- `cpp/cast` refuses `int` → enum (`QFont::Weight`) and a scoped enum →
  `int`. `cpp/unsafe-cast` does both.
- AOT compiles each module separately, so C++ shared between namespaces goes in
  a header both `:include`, not in one namespace's `cpp/raw`.
- Qt keeps signal lambdas and queued work in memory the GC doesn't scan, so
  they hold ids, not jank objects (see Behaviour). C++ reaches jank through a
  var looked up per call (`glimmer_qt::call_var`).
- `QString`'s `!=` doesn't resolve from jank (see `../docs/upstream-issues`).
  A `QSignalBlocker` in a `let` works: its destructor runs at the end of the
  `let`.
- In an AOT build, an unbox after a `let` that holds another unbox can refer to
  a local the `let` declared, and the C++ doesn't compile. Unbox each widget
  first, in the fn's outermost `let`.
- `cpp/delete` frees only what `cpp/new` allocated (with `GC_free`), so
  memory Qt allocated, like the layout items `QFormLayout::takeRow` returns, is
  freed in C++.
- C++ can't be redefined at the REPL: a second `cpp/raw` with the same
  function is a clang redefinition error, so a REPL-defined helper gets a new
  name per version. A `cpp/raw` and the first form using it must be evaluated
  separately: the form is analyzed before the `cpp/raw` runs.
- `(catch :default _ ...)` catches all three kinds of exception, but binds
  nil, so it can't rethrow.
- Work queued with `deleteLater()` must run before the process exits. Left to
  exit handlers, it runs after Qt has unloaded its platform plugin and crashes.
  The event loop flushes it.

## License

MIT, as upstream: Copyright (c) 2026 Isak Sky. The counter and hello examples
are adapted from upstream's. See `LICENSE`.
