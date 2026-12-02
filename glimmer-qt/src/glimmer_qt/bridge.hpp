#pragma once

/* The C++ half of glimmer-qt: what jank can't say directly. Plain (non-GC) `new`
 * for Qt-owned objects, catching jank exceptions before they unwind through
 * Qt's event loop, the containers' layout operations, and the few values that
 * aren't plain properties (size policies, fonts, palettes, combo items).
 * Widgets, properties and signals go through reflect.hpp; everything else is
 * called from jank. Included by
 * glimmer-qt.widget and glimmer-qt.core; jank's prelude (object_ref, make_box,
 * ...) is already in scope.
 *
 * Qt keeps lambdas and queued work in memory the GC doesn't scan, so none of
 * them holds a jank object: they hold a widget's or a job's id, and reach jank
 * through a var looked up when they run (call_var). A REPL redefinition of that
 * var takes effect at once. */

#include <QApplication>
#include <QBoxLayout>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMetaObject>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QWidget>

#include <exception>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace glimmer_qt
{
  using jank::runtime::object_ref;

  inline int argc{ 1 };
  inline char arg0[]{ "glimmer-qt" };
  inline char *argv[]{ arg0, nullptr };
  /* The first exception a callback threw, of any type, rethrown once the loop
   * returns. Function-local statics, so they are initialized after jank's
   * globals. exception_ptr storage isn't scanned by the GC, so a thrown jank
   * value is also kept here, in static storage, which is. */
  inline std::exception_ptr &pending_exception()
  {
    static std::exception_ptr e;
    return e;
  }

  inline object_ref &pending_value()
  {
    static object_ref e{ jank::runtime::jank_nil };
    return e;
  }

  inline QApplication *app()
  {
    static auto * const a{ new QApplication{ argc, argv } };
    return a;
  }

  /* Parent of every widget until it is appended, so none becomes a window. */
  inline QWidget *holder()
  {
    static auto * const h{ new QWidget };
    return h;
  }

  /* Call the fn in var ns/name. Looked up on every call: C++ holds no jank object
   * the GC can't see, and a REPL redefinition of the var takes effect at once. */
  template <typename... Args>
  object_ref call_var(char const * const ns, char const * const name, Args const... args)
  {
    auto const v{ jank::runtime::__rt_ctx->find_var(ns, name) };
    if(!v.is_some())
    {
      throw std::runtime_error{ std::string{ "glimmer-qt: no var " } + ns + "/" + name };
    }
    return v->deref().call(args...);
  }

  /* Offer a callback's exception to the running app's :on-error
   * (glimmer-qt.core/callback-failed!): true when it took it. */
  inline bool handled(object_ref const value, char const * const kind, std::string const &what)
  {
    try
    {
      return jank::runtime::truthy(call_var("glimmer-qt.core",
                                            "callback-failed!",
                                            value,
                                            jank::runtime::make_box(kind),
                                            jank::runtime::make_box(what.c_str())));
    }
    catch(...)
    {
      std::cerr << "glimmer-qt: :on-error threw" << std::endl;
      return false;
    }
  }

  /* Run a callback from Qt. Nothing may unwind through Qt's event loop: an
   * exception, jank value or jank runtime error alike goes to the app's
   * :on-error, and without one ends the loop instead. */
  template <typename F>
  void guard(F &&f)
  {
    try
    {
      f();
    }
    catch(...)
    {
      auto const thrown{ std::current_exception() };
      object_ref value{ jank::runtime::jank_nil };
      char const *kind{ "unknown" };
      std::string what{ "unknown exception" };
      try
      {
        throw;
      }
      catch(object_ref const &e)
      {
        value = e;
        kind = "value";
        what = jank::runtime::to_code_string(e).c_str();
      }
      catch(jank::error_ref const &e)
      {
        kind = "error";
        what = e->message.c_str();
      }
      catch(std::exception const &e)
      {
        kind = "exception";
        what = e.what();
      }
      catch(...)
      {
      }
      if(handled(value, kind, what))
      {
        return;
      }
      if(!pending_exception())
      {
        pending_value() = value;
        pending_exception() = thrown;
      }
      std::cerr << "glimmer-qt: callback threw " << what << std::endl;
      app()->exit(1);
    }
  }

  /* Run the handler widget `wid` has for `event` (glimmer-qt.widget/dispatch!)
   * with the signal's arguments, boxed. */
  template <typename... Args>
  void dispatch(long long const wid, std::string const &event, Args const... args)
  {
    using namespace jank::runtime;
    call_var("glimmer-qt.widget",
             "dispatch!",
             make_box(wid),
             make_box(event.c_str()),
             make_box<obj::persistent_vector>(detail::native_persistent_vector{ args... }));
  }

  /* Tell glimmer-qt.widget/forget! when Qt deletes widget `wid`. Qt deletes a
   * container's children with it, so this covers a whole removed subtree. */
  inline void track(QWidget * const w, long long const wid)
  {
    QObject::connect(w, &QObject::destroyed, [wid] {
      guard([&] { call_var("glimmer-qt.widget", "forget!", jank::runtime::make_box(wid)); });
    });
  }

  /* Rethrow what a callback threw during the loop, if anything. */
  inline void rethrow_pending()
  {
    auto const e{ pending_exception() };
    pending_exception() = nullptr;
    pending_value() = jank::runtime::jank_nil;
    if(e) std::rethrow_exception(e);
  }

  inline object_ref str(QString const &s)
  {
    return jank::runtime::make_box(s.toUtf8().constData());
  }

  inline QString qstr(char const * const s)
  {
    return QString::fromUtf8(s);
  }

  inline QWidget *box(bool const vertical)
  {
    auto * const w{ new QWidget{ holder() } };
    /* so a :style background paints on a plain QWidget */
    w->setAttribute(Qt::WA_StyledBackground);
    QBoxLayout * const l{ vertical ? static_cast<QBoxLayout *>(new QVBoxLayout{ w })
                                   : new QHBoxLayout{ w } };
    l->setContentsMargins(0, 0, 0, 0);
    return w;
  }

  /* The box holding a container's children; a scroll area's is inside it. */
  inline QBoxLayout *layout(QWidget * const w)
  {
    if(auto * const s = qobject_cast<QScrollArea *>(w)) return layout(s->widget());
    return qobject_cast<QBoxLayout *>(w->layout());
  }

  /* A scroll area around a vertical box whose children sit at the top. */
  inline QWidget *scroll()
  {
    auto * const s{ new QScrollArea{ holder() } };
    s->setWidgetResizable(true);
    s->setFrameShape(QFrame::NoFrame);
    auto * const inner{ box(true) };
    layout(inner)->setAlignment(Qt::AlignTop);
    s->setWidget(inner);
    return s;
  }

  inline void combo_clear(QWidget * const w)
  {
    QSignalBlocker const block{ w };
    static_cast<QComboBox *>(w)->clear();
  }

  inline void combo_add(QWidget * const w, char const * const label)
  {
    QSignalBlocker const block{ w };
    static_cast<QComboBox *>(w)->addItem(qstr(label));
  }

  inline QWidget *spacer()
  {
    auto * const w{ new QWidget{ holder() } };
    w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    return w;
  }

  inline QWidget *window(char const * const title, int const width, int const height)
  {
    app();
    auto * const w{ box(true) };
    w->setParent(nullptr);
    w->setWindowTitle(qstr(title));
    w->resize(width, height);
    return w;
  }

  /* After the event loop: delete the window now, and run the deleteLater()s
   * still queued, while the platform plugin is alive. Left to process exit, they
   * run after Qt has torn the plugin down. */
  inline void destroy_window(QWidget * const w)
  {
    delete w;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }

  /* key is the font prop (_glimmer_font_size or _glimmer_font_weight), v its
   * value, 0 when unset. The font is rebuilt from the requested attributes only;
   * Qt inherits every attribute a font leaves unset, so an unset prop reverts. */
  inline void set_font(QWidget * const w, char const * const key, int const v)
  {
    w->setProperty(key, v);
    QFont f;
    if(auto const px{ w->property("_glimmer_font_size").toInt() }; px > 0)
      f.setPixelSize(px);
    if(auto const weight{ w->property("_glimmer_font_weight").toInt() }; weight > 0)
      f.setWeight(static_cast<QFont::Weight>(weight));
    w->setFont(f);
  }

  inline void set_color(QWidget * const w, char const * const color)
  {
    if(!*color)
    {
      w->setPalette(QPalette{});
      return;
    }
    auto p{ w->palette() };
    p.setColor(QPalette::WindowText, QColor::fromString(qstr(color)));
    p.setColor(QPalette::Text, QColor::fromString(qstr(color)));
    w->setPalette(p);
  }

  /* Expand along one axis, or put back the policy the widget had before glimmer
   * first changed it. */
  inline void set_expand(QWidget * const w, bool const horizontal, bool const expand)
  {
    auto p{ w->sizePolicy() };
    auto const key{ horizontal ? "_glimmer_hpolicy" : "_glimmer_vpolicy" };
    if(!w->property(key).isValid())
      w->setProperty(key, static_cast<int>(horizontal ? p.horizontalPolicy() : p.verticalPolicy()));
    auto const policy{ expand ? QSizePolicy::Expanding
                              : static_cast<QSizePolicy::Policy>(w->property(key).toInt()) };
    horizontal ? p.setHorizontalPolicy(policy) : p.setVerticalPolicy(policy);
    w->setSizePolicy(p);
  }

  /* The layout of any container that has one, a scroll area's inside it. */
  inline QLayout *any_layout(QWidget * const w)
  {
    if(auto * const s = qobject_cast<QScrollArea *>(w)) return any_layout(s->widget());
    return w->layout();
  }

  inline void set_padding(QWidget * const w, int const p)
  {
    any_layout(w)->setContentsMargins(p, p, p, p);
  }

  inline void set_spacing(QWidget * const w, int const v)
  {
    any_layout(w)->setSpacing(v);
  }

  inline void append(QWidget * const parent, QWidget * const child)
  {
    layout(parent)->addWidget(child);
  }

  inline void reorder(QWidget * const parent, QWidget * const child, QWidget * const sibling)
  {
    auto * const l{ layout(parent) };
    l->removeWidget(child);
    l->insertWidget(sibling ? l->indexOf(sibling) + 1 : 0, child);
  }

  inline void replace(QWidget * const parent, QWidget * const old, QWidget * const neu)
  {
    delete layout(parent)->replaceWidget(old, neu);
    old->deleteLater();
  }

  inline void remove(QWidget * const parent, QWidget * const child)
  {
    layout(parent)->removeWidget(child);
    child->hide();
    child->deleteLater();
  }

  /* Containers that aren't a box. Each takes its children in a way of its own;
   * glimmer-qt.widget gives every one the same four operations over these. */

  /* A group box whose children stack in a vertical box. */
  inline QWidget *group()
  {
    auto * const g{ new QGroupBox{ holder() } };
    new QVBoxLayout{ g };
    return g;
  }

  /* A plain widget laying its children out in a grid, each in the cell its
   * :row and :column give (set_cell). */
  inline QWidget *grid()
  {
    auto * const w{ new QWidget{ holder() } };
    w->setAttribute(Qt::WA_StyledBackground);
    (new QGridLayout{ w })->setContentsMargins(0, 0, 0, 0);
    return w;
  }

  /* A plain widget laying its children out as the fields of a form, each with
   * its :form-label beside it. */
  inline QWidget *form()
  {
    auto * const w{ new QWidget{ holder() } };
    w->setAttribute(Qt::WA_StyledBackground);
    (new QFormLayout{ w })->setContentsMargins(0, 0, 0, 0);
    return w;
  }

  /* A stack's or tabs' :current-index: kept on the container, since the pages
   * may not be there yet, and set as soon as there is such a page. */
  inline void set_current(QWidget * const p, int const i)
  {
    p->setProperty("_glimmer_current", i);
    if(i >= 0 && i < p->property("count").toInt())
    {
      QSignalBlocker const block{ p };
      p->setProperty("currentIndex", i);
    }
  }

  /* Around a child operation: afterwards, a stack or tabs shows the page its
   * :current-index gives, or else the index it showed before, rather than
   * wherever inserting or removing pages moved it. A no-op for containers
   * without a current index. */
  struct current_kept
  {
    QWidget * const container;
    QVariant const before{ container->property("currentIndex") };

    ~current_kept()
    {
      if(!before.isValid()) return;
      auto const want{ container->property("_glimmer_current") };
      auto const i{ want.isValid() ? want.toInt() : before.toInt() };
      if(i >= 0 && i < container->property("count").toInt())
        container->setProperty("currentIndex", i);
    }
  };

  /* Take `child` out of `container` at once, and delete it later: reparenting
   * removes it from a splitter, a stack, tabs or a grid. The container's own
   * signals (a stack's currentChanged, ...) don't reach handlers meanwhile. */
  inline void detach(QWidget * const container, QWidget * const child)
  {
    QSignalBlocker const block{ container };
    current_kept const keep{ container };
    child->hide();
    child->setParent(holder());
    child->deleteLater();
  }

  inline int splitter_index(QWidget * const p, QWidget * const c)
  {
    return static_cast<QSplitter *>(p)->indexOf(c);
  }

  /* At index i, or last for -1. A child the splitter holds already moves there. */
  inline void splitter_insert(QWidget * const p, QWidget * const c, int const i)
  {
    static_cast<QSplitter *>(p)->insertWidget(i, c);
  }

  inline int stack_index(QWidget * const p, QWidget * const c)
  {
    return static_cast<QStackedWidget *>(p)->indexOf(c);
  }

  inline void stack_insert(QWidget * const p, QWidget * const c, int const i)
  {
    QSignalBlocker const block{ p };
    current_kept const keep{ p };
    static_cast<QStackedWidget *>(p)->insertWidget(i, c);
  }

  inline void stack_move(QWidget * const p, QWidget * const c, int const i)
  {
    QSignalBlocker const block{ p };
    current_kept const keep{ p };
    auto * const s{ static_cast<QStackedWidget *>(p) };
    s->removeWidget(c);
    s->insertWidget(i, c);
  }

  inline int tabs_index(QWidget * const p, QWidget * const c)
  {
    return static_cast<QTabWidget *>(p)->indexOf(c);
  }

  /* A page labelled with its :tab-label. */
  inline void tabs_insert(QWidget * const p, QWidget * const c, int const i)
  {
    QSignalBlocker const block{ p };
    current_kept const keep{ p };
    static_cast<QTabWidget *>(p)->insertTab(i, c, c->property("_glimmer_tab").toString());
  }

  /* The tab bar moves the page with its tab. */
  inline void tabs_move(QWidget * const p, QWidget * const c, int const i)
  {
    QSignalBlocker const block{ p };
    current_kept const keep{ p };
    auto * const t{ static_cast<QTabWidget *>(p) };
    t->tabBar()->moveTab(t->indexOf(c), i);
  }

  inline QFormLayout *form_layout(QWidget * const p)
  {
    return static_cast<QFormLayout *>(p->layout());
  }

  inline int form_index(QWidget * const p, QWidget * const c)
  {
    int row{ -1 };
    QFormLayout::ItemRole role{};
    form_layout(p)->getWidgetPosition(c, &row, &role);
    return row;
  }

  inline void form_insert(QWidget * const p, QWidget * const c, int const i)
  {
    form_layout(p)->insertRow(i, c->property("_glimmer_form_label").toString(), c);
  }

  /* Take c's row out of the form, keeping c. The label goes. */
  inline void form_take(QWidget * const p, QWidget * const c)
  {
    auto const row{ form_layout(p)->takeRow(c) };
    if(row.labelItem)
    {
      if(auto * const label = row.labelItem->widget())
      {
        label->hide();
        label->deleteLater();
      }
      delete row.labelItem;
    }
    delete row.fieldItem;
  }

  inline void form_remove(QWidget * const p, QWidget * const c)
  {
    form_take(p, c);
    detach(p, c);
  }

  inline void form_move(QWidget * const p, QWidget * const c, int const i)
  {
    form_take(p, c);
    form_insert(p, c, i);
  }

  inline int cell_prop(QWidget * const w, char const * const key, int const otherwise)
  {
    auto const v{ w->property(key) };
    return v.isValid() ? v.toInt() : otherwise;
  }

  inline void grid_add(QWidget * const p, QWidget * const c)
  {
    static_cast<QGridLayout *>(p->layout())
      ->addWidget(c,
                  cell_prop(c, "_glimmer_row", 0),
                  cell_prop(c, "_glimmer_column", 0),
                  cell_prop(c, "_glimmer_row_span", 1),
                  cell_prop(c, "_glimmer_column_span", 1));
  }

  /* A child's place in its container, kept on it as a dynamic property, so
   * it applies when the child is added and moves it if it is in place. */
  inline void set_tab_label(QWidget * const w, char const * const s)
  {
    w->setProperty("_glimmer_tab", qstr(s));
    /* a page sits in the tab widget's own stack */
    auto * const stack{ w->parentWidget() };
    if(auto * const t = stack ? qobject_cast<QTabWidget *>(stack->parentWidget()) : nullptr)
    {
      if(auto const i{ t->indexOf(w) }; i >= 0) t->setTabText(i, qstr(s));
    }
  }

  inline void set_form_label(QWidget * const w, char const * const s)
  {
    w->setProperty("_glimmer_form_label", qstr(s));
    auto * const p{ w->parentWidget() };
    if(auto * const f = p ? qobject_cast<QFormLayout *>(p->layout()) : nullptr)
    {
      if(auto * const label = qobject_cast<QLabel *>(f->labelForField(w))) label->setText(qstr(s));
    }
  }

  inline void set_cell(QWidget * const w, char const * const key, int const v)
  {
    w->setProperty(key, v);
    auto * const p{ w->parentWidget() };
    if(auto * const g = p ? qobject_cast<QGridLayout *>(p->layout()) : nullptr)
    {
      g->removeWidget(w);
      grid_add(p, w);
    }
  }

  /* Run job `job` (glimmer-qt.core/run-job!) on the GUI thread after delay_ms.
   * The window owns the work: deleting it cancels whatever has not run yet. */
  inline std::mutex post_mutex;
  inline QWidget *post_window{};
  inline long long post_generation{};

  inline long long enable_posts(QWidget *w)
  {
    std::lock_guard lock{post_mutex};
    post_window = w;
    return ++post_generation;
  }

  inline void disable_posts()
  {
    std::lock_guard lock{post_mutex};
    post_window = nullptr;
  }

  inline bool post(long long const generation, long long const job, int const delay_ms)
  {
    std::lock_guard lock{post_mutex};
    if(!post_window || generation != post_generation) return false;
    auto task = [job] {
      guard([&] { call_var("glimmer-qt.core", "run-job!", jank::runtime::make_box(job)); });
    };
    if(delay_ms == 0)
      return QMetaObject::invokeMethod(post_window, task, Qt::QueuedConnection);
    QTimer::singleShot(delay_ms, post_window, task);
    return true;
  }
}
