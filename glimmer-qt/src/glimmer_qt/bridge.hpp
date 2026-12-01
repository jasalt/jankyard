#pragma once

/* The C++ half of glimmer-qt: what jank can't say directly. Plain (non-GC) `new`
 * for Qt-owned objects, lambdas for signal connections, and catching jank
 * exceptions before they unwind through Qt's event loop. Everything else is
 * called from jank. Included by glimmer-qt.widget and glimmer-qt.core; jank's
 * prelude (object_ref, make_box, ...) is already in scope. */

#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QWidget>

#include <exception>
#include <iostream>
#include <mutex>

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

  /* Run a callback from Qt. Nothing may unwind through Qt's event loop: an
   * exception, jank value or jank runtime error alike, ends the loop instead. */
  template <typename F>
  void guard(F &&f)
  {
    try
    {
      f();
    }
    catch(...)
    {
      std::string what{ "unknown exception" };
      try
      {
        throw;
      }
      catch(object_ref const &e)
      {
        if(!pending_exception()) pending_value() = e;
        what = jank::runtime::to_code_string(e).c_str();
      }
      catch(jank::error_ref const &e)
      {
        what = e->message.c_str();
      }
      catch(std::exception const &e)
      {
        what = e.what();
      }
      catch(...)
      {
      }
      if(!pending_exception()) pending_exception() = std::current_exception();
      std::cerr << "glimmer-qt: callback threw " << what << std::endl;
      app()->exit(1);
    }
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

  inline QWidget *label() { return new QLabel{ holder() }; }
  inline QWidget *button() { return new QPushButton{ holder() }; }
  inline QWidget *entry() { return new QLineEdit{ holder() }; }
  inline QWidget *check() { return new QCheckBox{ holder() }; }
  inline QWidget *slider() { return new QSlider{ Qt::Horizontal, holder() }; }
  inline QWidget *progress() { return new QProgressBar{ holder() }; }
  inline QWidget *combo() { return new QComboBox{ holder() }; }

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

  inline void combo_select(QWidget * const w, int const index)
  {
    QSignalBlocker const block{ w };
    static_cast<QComboBox *>(w)->setCurrentIndex(index);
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

  inline void set_text(QWidget * const w, char const * const s)
  {
    QSignalBlocker const block{ w };
    if(auto * const x = qobject_cast<QLabel *>(w)) x->setText(qstr(s));
    else if(auto * const x = qobject_cast<QAbstractButton *>(w)) x->setText(qstr(s));
    /* setText moves the cursor to the end even for the same text, which would
     * make the cursor jump while the user types in the middle */
    else if(auto * const x = qobject_cast<QLineEdit *>(w))
    {
      if(x->text() != qstr(s)) x->setText(qstr(s));
    }
  }

  inline void set_wrap(QWidget * const w, bool const v)
  {
    static_cast<QLabel *>(w)->setWordWrap(v);
  }

  inline void set_default(QWidget * const w, bool const v)
  {
    static_cast<QPushButton *>(w)->setDefault(v);
  }

  inline void set_style(QWidget * const w, char const * const s)
  {
    w->setStyleSheet(qstr(s));
  }

  inline void set_placeholder(QWidget * const w, char const * const s)
  {
    static_cast<QLineEdit *>(w)->setPlaceholderText(qstr(s));
  }

  inline void set_checked(QWidget * const w, bool const v)
  {
    QSignalBlocker const block{ w };
    static_cast<QAbstractButton *>(w)->setChecked(v);
  }

  inline void set_bound(QWidget * const w, bool const lower, int const v)
  {
    QSignalBlocker const block{ w };
    if(auto * const x = qobject_cast<QSlider *>(w))
      lower ? x->setMinimum(v) : x->setMaximum(v);
    else if(auto * const x = qobject_cast<QProgressBar *>(w))
      lower ? x->setMinimum(v) : x->setMaximum(v);
  }

  inline void set_value(QWidget * const w, int const v)
  {
    QSignalBlocker const block{ w };
    if(auto * const x = qobject_cast<QSlider *>(w)) x->setValue(v);
    /* A progress bar ignores an out-of-range value rather than clamping it. */
    else if(auto * const x = qobject_cast<QProgressBar *>(w))
      x->setValue(qBound(x->minimum(), v, x->maximum()));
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

  inline void set_padding(QWidget * const w, int const p)
  {
    layout(w)->setContentsMargins(p, p, p, p);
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

  inline void on_clicked(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QAbstractButton *>(w), &QAbstractButton::clicked,
                     [f] { guard([&] { f.call(); }); });
  }

  inline void on_toggled(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QAbstractButton *>(w), &QAbstractButton::toggled,
                     [f](bool const v) { guard([&] { f.call(jank::runtime::make_box(v)); }); });
  }

  inline void on_text(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QLineEdit *>(w), &QLineEdit::textChanged,
                     [f](QString const &s) { guard([&] { f.call(str(s)); }); });
  }

  inline void on_return(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QLineEdit *>(w), &QLineEdit::returnPressed,
                     [f] { guard([&] { f.call(); }); });
  }

  /* activated: a user's choice only, not a programmatic change */
  inline void on_activated(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QComboBox *>(w), &QComboBox::activated,
                     [f](int const i) { guard([&] { f.call(jank::runtime::make_box(i)); }); });
  }

  inline void on_value(QWidget * const w, object_ref const f)
  {
    QObject::connect(static_cast<QSlider *>(w), &QSlider::valueChanged,
                     [f](int const v) { guard([&] { f.call(jank::runtime::make_box(v)); }); });
  }

  /* Automation, for smoke tests: find by objectName (the :id prop) and act as a
   * user would, so the change goes through the same signals. */
  inline QWidget *find(QWidget * const root, char const * const id)
  {
    return root->findChild<QWidget *>(qstr(id));
  }

  /* Each action returns false when w is not the kind of widget it acts on. */
  inline bool click(QWidget * const w)
  {
    auto * const b{ qobject_cast<QAbstractButton *>(w) };
    if(b) b->click();
    return b;
  }

  inline bool type(QWidget * const w, char const * const s)
  {
    auto * const e{ qobject_cast<QLineEdit *>(w) };
    if(e) e->setText(qstr(s));
    return e;
  }

  inline bool choose(QWidget * const w, int const index)
  {
    auto * const c{ qobject_cast<QComboBox *>(w) };
    if(c && index >= 0 && index < c->count())
    {
      c->setCurrentIndex(index);
      emit c->activated(index);
      return true;
    }
    return false;
  }

  inline bool press_return(QWidget * const w)
  {
    auto * const e{ qobject_cast<QLineEdit *>(w) };
    if(e) emit e->returnPressed();
    return e;
  }

  inline object_ref text_of(QWidget * const w)
  {
    if(auto * const x = qobject_cast<QLabel *>(w)) return str(x->text());
    if(auto * const x = qobject_cast<QAbstractButton *>(w)) return str(x->text());
    if(auto * const x = qobject_cast<QLineEdit *>(w)) return str(x->text());
    if(auto * const x = qobject_cast<QComboBox *>(w)) return str(x->currentText());
    return jank::runtime::jank_nil;
  }

  inline int cursor_of(QWidget * const w)
  {
    auto * const e{ qobject_cast<QLineEdit *>(w) };
    return e ? e->cursorPosition() : -1;
  }

  inline void set_cursor(QWidget * const w, int const position)
  {
    if(auto * const e = qobject_cast<QLineEdit *>(w)) e->setCursorPosition(position);
  }

  /* Insert at the cursor, as typing does. */
  inline bool insert(QWidget * const w, char const * const s)
  {
    auto * const e{ qobject_cast<QLineEdit *>(w) };
    if(e) e->insert(qstr(s));
    return e;
  }

  inline object_ref value_of(QWidget * const w)
  {
    if(auto * const x = qobject_cast<QAbstractSlider *>(w)) return jank::runtime::make_box(x->value());
    if(auto * const x = qobject_cast<QProgressBar *>(w)) return jank::runtime::make_box(x->value());
    if(auto * const x = qobject_cast<QComboBox *>(w)) return jank::runtime::make_box(x->currentIndex());
    return jank::runtime::jank_nil;
  }

  inline bool expands(QWidget * const w, bool const horizontal)
  {
    auto const p{ w->sizePolicy() };
    return (horizontal ? p.horizontalPolicy() : p.verticalPolicy()) == QSizePolicy::Expanding;
  }

  inline object_ref style_of(QWidget * const w)
  {
    return str(w->styleSheet());
  }

  inline object_ref font_of(QWidget * const w)
  {
    return str(w->font().toString());
  }

  inline int unattached_count()
  {
    return holder()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly).size();
  }

  /* Save what w shows as an image file (the format by its extension). */
  inline bool grab(QWidget * const w, char const * const path)
  {
    return w->grab().save(qstr(path));
  }

  inline int children_of(QWidget * const w)
  {
    auto * const l{ layout(w) };
    return l ? l->count() : 0;
  }

  /* Run f on the GUI thread after delay_ms. `context` owns the work: deleting it
   * cancels whatever has not run yet. */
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

  inline bool post(long long generation, object_ref f, int delay_ms)
  {
    std::lock_guard lock{post_mutex};
    if(!post_window || generation != post_generation) return false;
    auto job = [f] { guard([&] { f.call(); }); };
    if(delay_ms == 0)
      return QMetaObject::invokeMethod(post_window, job, Qt::QueuedConnection);
    QTimer::singleShot(delay_ms, post_window, job);
    return true;
  }
}
