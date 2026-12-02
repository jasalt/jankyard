# The C++/jank boundary: glimmer and glimmer-qt

Code is jank unless one of three reasons keeps it in C++:

- **Hard limit:** C++, Qt or jank's design rules it out, and that isn't expected to change.
- **Not yet in jank:** jank lacks something today. The reference says what, and the
  item comes back to the list below once jank has it.
- **Performance (measured):** a measurement shows jank is too slow here.

A row marked **To move** has no reason left: the move is on the list below.

Every claim below was checked on 2026-12-02 against jank `main` at
[`15a4be9`](https://github.com/jank-lang/jank/commit/15a4be957ebe655fd2ef1b9cc1c8221798c94fdd)
(clang and LLVM 23.1.0) and Qt 6.11.2. "Validated" means a probe ran the jank
form. Drafts for jank issues are in [`upstream-issues/`](upstream-issues/), and
[`upstream-issues/jank-issues.md`](upstream-issues/jank-issues.md) maps the existing ones.
When code crosses the boundary, update this file in the same commit.

This covers `glimmer/` and `glimmer-qt/`. `slipstream/` documents its own
boundary in its README.

## What is still C++, and why

| C++ | Where | Reason |
|---|---|---|
| The class list, and constructing a class by name | `reflect.hpp`: `GLIMMER_QT_CLASSES`, `create_class` | **Hard limit.** Qt can't construct a widget from its name: `QMetaObject::newInstance` needs `Q_INVOKABLE` constructors, which widgets don't have. And jank types aren't first-class values ("there is no runtime reflection", [book](https://book.jank-lang.org/reference/error/analyze/invalid-cpp-type-position.html)), so each class has to be named in code. That code could be jank calling a `make<T>()` template once the next row is fixed. |
| Plain `new` for objects Qt owns | `bridge.hpp`: `app`, `holder`, `box`, `scroll`, `spacer`, `group`, `grid`, `form`, `window`; `reflect.hpp`: `create_class` | **Not yet in jank.** `cpp/new` allocates on jank's GC heap ("all values allocated via `cpp/new` are tracked by jank's GC", [book](https://book.jank-lang.org/dev/ir.html)). Qt deletes its children with a plain `delete`, so it needs memory the GC doesn't own. Explicit template arguments for free functions (draft [`explicit-function-template-args`](upstream-issues/2026-12-02-jank-explicit-function-template-args/)) would let jank call one `make<T>()`. |
| Deleting the window | `bridge.hpp`: `destroy_window` | **Not yet in jank.** `cpp/delete` frees only `cpp/new` allocations ([book](https://book.jank-lang.org/dev/ir.html)). |
| The generic signal receiver | `reflect.hpp`: `receiver` (a `QObject` overriding `qt_metacall`) | **Not yet in jank.** "There isn't yet a way to define new types using jank's syntax" ([book](https://book.jank-lang.org/cpp-interop/native-types.html)). [#1069](https://github.com/jank-lang/jank/issues/1069) `cpp/struct` is a start, but this needs inheritance and a virtual override. |
| Callables Qt calls: the destroyed hook, queued work, timers | `bridge.hpp`: `track`, `post`, `call_var`, `dispatch` | **Not yet in jank.** A jank fn can't be made a C++ lambda or function pointer (same as the row above). They hold ids, not jank objects (see glimmer-qt's README). |
| The exception guard around every call from Qt | `bridge.hpp`: `guard`, `handled`, `pending_exception`, `rethrow_pending` | **Not yet in jank.** It wraps the C++ callables above. A jank catch-all binds nil (draft [`catch-default-binds-nil`](upstream-issues/2026-12-02-jank-catch-default-binds-nil/)), and jank code throws three kinds of exception ([#1029](https://github.com/jank-lang/jank/issues/1029)). |
| Child operations of boxes, splitters, stacks, tabs, forms and grids; a tab's or form row's label; combo items; the scroll area's inner layout | `bridge.hpp`: `append` … `remove`, `*_insert`, `*_index`, `*_move`, `detach`, `form_*`, `grid_add`, `set_tab_label`, `set_form_label`, `set_cell`, `combo_clear`, `combo_add`, `layout`, `any_layout` | **Not yet in jank.** Each needs the concrete class (`QBoxLayout::insertWidget`, `QSplitter`, `QComboBox`, …), but jank refuses base-to-derived casts (draft [`cpp-cast-downcast`](upstream-issues/2026-12-02-jank-cpp-cast-downcast/)), and `qobject_cast<T>` needs explicit template arguments (draft above). Adding, removing and replacing through `QLayout` works from jank (validated), but stays beside the reorder that can't. |
| Font weight, size policies | `bridge.hpp`: `set_font`, `set_expand` | **To move.** `cpp/cast` refuses `int` → `QFont::Weight` and `int` → `QSizePolicy::Policy`, but `cpp/unsafe-cast` does both (validated). `cpp/cast` is in draft [`cpp-cast-downcast`](upstream-issues/2026-12-02-jank-cpp-cast-downcast/). Font size works from jank (validated). |
| Text colour | `bridge.hpp`: `set_color` | **To move.** `QPalette::setColor` works from jank (validated). It needs a copy of the palette, `(cpp/QPalette. (.palette w))`, as the C++ makes: `.palette` returns a `const QPalette &`, which is why the first probe found no overload. |
| `QString` to and from jank strings | `bridge.hpp`: `str`, `qstr` | **Not yet in jank.** A jank fn can't take or return a `QString` ([book](https://book.jank-lang.org/cpp-interop/native-values.html), [#47](https://github.com/jank-lang/jank/issues/47)). These one-liners keep call sites short. |
| Reading a class's properties and signals, writing by name, `QVariant` to jank | `reflect.hpp`: `prop_*`, `read_prop`, `write_*`, `method_count`, `signal_name`, `to_jank` | **Not yet in jank.** Every call works from jank (validated: a property's name, a write by name, a `typeId` against `QMetaType::Bool`). But `QVariant`, `QMetaProperty` and `QMetaMethod` can't cross jank fn boundaries ([#47](https://github.com/jank-lang/jank/issues/47)), so the jank version would be macros or one long fn. The specs built from these are jank (`reflect.jank`). |
| Test automation | `automation.hpp` | **Not yet in jank.** Type checks and typed actions downcast (as above). Test-only. |
| Walking a sorted map from a key | glimmer `core.jank`: `glimmer_sorted_entry` (`cpp/raw`) | **Not yet in jank.** `subseq` and `rsubseq` are `TODO`s in jank's `clojure.core`. Sorted maps copy on every `assoc` ([#354](https://github.com/jank-lang/jank/issues/354)), which is also glimmer's one failing perf test. |

No code is in C++ for performance.

## Measurements

Both measured under the JIT on 2026-12-02. Neither justified keeping code in C++.

| What | Result | Decision |
|---|---|---|
| glimmer's process-wide `deref` rebinding | 41 ns a call against 6 ns for jank's own. A re-render of 1000 keyed rows (mock backend, 51–54 ms) does 7016 derefs, about 0.25 ms, or 0.5%. | Stays jank: the reconciler doesn't get a deref of its own. (glimmer README) |
| A prop write by name (reflection) | Direct `setToolTip`: 150 ns. By name in C++ (`QMetaProperty`, signal blocker): 390–400 ns. `reflect/write-prop!` from jank: 1.9–2.0 µs. | Reflection stays: about 2 ms for a render patching 1000 props, with no per-widget code. The jank side's overhead is an optimization item below. |

## Moved to jank

| What | Was | Commit |
|---|---|---|
| Per-widget constructors and setters, and the six signal connectors | `bridge.hpp` | `0168f0f` (reflection) |
| An entry's text rule and a progress bar's clamp | `bridge.hpp` | `0168f0f` |
| Keeping a stack's or tabs' current page | `bridge.hpp`: `set_current`, `current_kept` | `223ad4a` |
| Layout padding and spacing | `bridge.hpp`: `set_padding`, `set_spacing` | `28056f7` |
| Polling a timed `deref` | glimmer `ratom.jank`: `cpp/raw` sleep helper | `0689dcb` |

## To validate and implement in jank

Each item: what to do, and what it waits on.

- [ ] **Typed pointers from constructors**, to do container operations without
  downcasts. A constructor returning `QSplitter*`, boxed as such and upcast for
  `:ptr`, would let the splitter, stack, tabs and combo operations move to jank.
  Validate: does `cpp/box`/`cpp/unbox` keep a `QSplitter*`, and does jank upcast
  it to `QWidget*`?
- [ ] **Box add, remove and replace through `QLayout`.** Validated. Move them
  once reorder can (needs `QBoxLayout`, so the downcast draft or the item above).
- [ ] **Move `set_font`, `set_expand` and `set_color` to jank.** Validated: font
  size, `cpp/unsafe-cast` to `QFont::Weight` and `QSizePolicy::Policy`, and
  `setColor` on a copied palette with a colour from `QColor::fromString`.
- [ ] **Queued work and timers through the receiver.** A `QTimer` connected by
  name and started with `QMetaObject::invokeMethod(timer, "start")` would
  remove `post`'s lambdas. Validate thread safety from a worker thread.
- [ ] **Meta-object helpers in jank** once [#47](https://github.com/jank-lang/jank/issues/47)
  lets fns take native values. Every call is validated.
- [ ] **Hoist the kind dispatch out of `write-prop!`** (perf). Build one setter
  per kind when the spec is made, and measure against the 1.9–2.0 µs above.
- [ ] **`subseq`/`rsubseq`** once jank ports them: drop `glimmer_sorted_entry`.
- [ ] **The class list as jank code** calling `make<T>()`, once explicit
  template arguments and memory the GC doesn't own are available.
- [ ] **Automation without downcasts:** `QObject::inherits` for the type
  checks, `invokeMethod` for actions that are slots (`click`, `setText`).
- [ ] Watch upstream: [#1069](https://github.com/jank-lang/jank/issues/1069),
  [#47](https://github.com/jank-lang/jank/issues/47),
  [#1029](https://github.com/jank-lang/jank/issues/1029),
  [#354](https://github.com/jank-lang/jank/issues/354),
  [#413](https://github.com/jank-lang/jank/issues/413) (`QString`'s `!=`), and
  [#324](https://github.com/jank-lang/jank/issues/324): direct linking would
  bypass glimmer's `deref` rebinding.
