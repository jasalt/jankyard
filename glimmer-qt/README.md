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
in a few hundred lines. `bridge.hpp` holds only what jank can't express
directly:

- plain (non-GC) `new` for objects Qt owns,
- lambdas for signal connections that call back into jank,
- catching jank exceptions before they unwind through Qt's event loop.

Everything else is jank calling Qt.

The hiccup vocabulary and event signatures follow upstream's, for the widgets
there are. Upstream also has tray icons, services, media, multiple windows,
pointer areas, image/text-area/scroll widgets and QML extensions. Those are not
ported.

```
src/glimmer_qt/core.jank        the backend map, event loop, later!, quit!
src/glimmer_qt/widget.jank      tag specs: constructor, props, events
src/glimmer_qt/bridge.hpp       the C++ half (included by the jank namespaces)
src/glimmer_qt/automation.jank  find by :id, click, type, read text, screenshot: for tests
examples/glimmer_qt/            counter and hello (from upstream), todo
test/glimmer_qt/smoke_test.jank drives all three examples in a real event loop
```

## Widgets

| Tag | Props | Events |
|---|---|---|
| `:vbox`, `:hbox` | `:spacing` `:padding` | |
| `:scroll` | `:spacing` `:padding` (children stack at the top, scrolling) | |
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
`"background: #222; border-radius: 6px"`). An unknown tag, prop or event throws. A prop a
render drops goes back to its default; `:hexpand`/`:vexpand` false and dropped
font props restore what the widget had before.

Behaviour:

- **Values set by a render never re-enter a handler.** Every programmatic write
  runs under a `QSignalBlocker`, so the setter-fires-signal loop that the GTK
  backend has to suppress by hand can't happen.
- **Handlers can change on any render.** Each event is connected once and
  calls whatever handler the latest render gave, so `:on-click (when ok? f)`
  works.
- **Range props apply together.** A slider's or progress bar's `:min`, `:max`
  and `:value` are set in that order, all three whenever one changes, so the
  order in the props map doesn't matter and a value a narrower range clamped
  comes back when the range widens.
- **Controlled values compare old with new props.** An entry's `:text` is set
  only when the prop changes, so a re-render never clobbers typing.
- **Adding widgets.** `glimmer-qt.widget/register!` adds a tag:

  ```clojure
  {:ctor #(cpp/box (make-it))
   :props {:k [(fn [w v] ...) default]}
   :events {:on-x (fn [w f] ...)}
   :container? bool}
  ```

  `(w/ptr w)` gives a widget's `QWidget*`. A `:container?` widget must have a
  `QBoxLayout`, which holds its children, or be a `QScrollArea` around a widget
  that has one; other kinds of container (a grid, tabs) need their own child
  operations first.

`ui/run` options: `:title`, `:width`, `:height`, `:on-ready` (a thunk run on the
GUI thread once the window shows) and `:auto-quit-ms`. The app quits when its
window closes. `glimmer-qt.core/later!` runs work on the GUI thread; with no
delay it is safe from any thread, which is what glimmer uses to move re-renders
there. Work belongs to the running app: closing the window cancels what is
still queued, and scheduling with no app running throws.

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

Status: 68 of 68 smoke assertions pass, on `offscreen` and on `xcb` (Xvfb).
Besides the examples, the smoke test covers handlers that come and go, range
props, prop resets, failed creation, exceptions from handlers, scheduling
across runs, style sheets, combos, scrolling lists and typing mid-text.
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
- `cpp/unsafe-cast` refuses downcasts (`QWidget*` to `QLabel*`), and static
  members can't be called through an instance. Use `(cpp/QCoreApplication.quit)`
  for the latter. Downcasts live in `bridge.hpp`.
- AOT compiles each module separately, so C++ shared between namespaces goes in
  a header both `:include`, not in one namespace's `cpp/raw`.
- Qt keeps signal lambdas in memory the GC doesn't scan. The jank fns they call
  stay reachable from glimmer's instance tree, and posted work from an atom
  until it runs.
- Work queued with `deleteLater()` must run before the process exits. Left to
  exit handlers, it runs after Qt has unloaded its platform plugin and crashes.
  The event loop flushes it.

## License

MIT, as upstream: Copyright (c) 2026 Isak Sky. The counter and hello examples
are adapted from upstream's. See `LICENSE`.
