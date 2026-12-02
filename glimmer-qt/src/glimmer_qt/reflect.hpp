#pragma once

/* Reflection over Qt's meta-object system (glimmer-qt.reflect): construct a
 * widget class by name, list and write its Q_PROPERTYs by name, and connect
 * any of its signals by name. Every tag's spec is built from these in jank. */

#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QCommandLinkButton>
#include <QDateTimeEdit>
#include <QDial>
#include <QFontComboBox>
#include <QGroupBox>
#include <QKeySequenceEdit>
#include <QLCDNumber>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolButton>

#include <algorithm>
#include <cstring>
#include <vector>

#include "glimmer_qt/bridge.hpp"

/* The classes :qt/ tags can name. Qt can't construct a widget from its name
 * alone: QMetaObject::newInstance needs Q_INVOKABLE constructors. */
#define GLIMMER_QT_CLASSES(X)                                                    \
  X(QCalendarWidget) X(QCheckBox) X(QComboBox) X(QCommandLinkButton) X(QDateEdit) \
  X(QDateTimeEdit) X(QDial) X(QDoubleSpinBox) X(QFontComboBox) X(QFrame)        \
  X(QGroupBox) X(QKeySequenceEdit) X(QLCDNumber) X(QLabel) X(QLineEdit)         \
  X(QListWidget) X(QPlainTextEdit) X(QProgressBar) X(QPushButton)              \
  X(QRadioButton) X(QScrollArea) X(QScrollBar) X(QSlider) X(QSpinBox)          \
  X(QSplitter) X(QStackedWidget) X(QTabWidget) X(QTextEdit) X(QTimeEdit)       \
  X(QToolButton) X(QWidget)

namespace glimmer_qt
{
  /* A new widget of class `name`, or nullptr for a class not listed above. */
  inline QWidget *create_class(char const * const name)
  {
#define GLIMMER_QT_CREATE(T)                                                     \
  if(!std::strcmp(name, #T))                                                     \
    return new T{ holder() };
    GLIMMER_QT_CLASSES(GLIMMER_QT_CREATE)
#undef GLIMMER_QT_CREATE
    return nullptr;
  }

  /* A Qt value as a jank one: numbers, booleans and strings box; enums give
   * their number; anything else convertible to a string gives that. */
  inline object_ref to_jank(QVariant const &v)
  {
    using namespace jank::runtime;
    switch(v.typeId())
    {
      case QMetaType::Bool:
        return make_box(v.toBool());
      case QMetaType::Int:
      case QMetaType::UInt:
      case QMetaType::Short:
      case QMetaType::UShort:
      case QMetaType::Long:
      case QMetaType::ULong:
      case QMetaType::LongLong:
      case QMetaType::ULongLong:
        return make_box(v.toLongLong());
      case QMetaType::Double:
      case QMetaType::Float:
        return make_box(v.toDouble());
      case QMetaType::QString:
        return str(v.toString());
      default:
        break;
    }
    if(v.metaType().flags() & QMetaType::IsEnumeration)
      return make_box(v.toLongLong());
    if(v.canConvert<QString>())
      return str(v.toString());
    return jank_nil;
  }

  inline int prop_count(QWidget * const w)
  {
    return w->metaObject()->propertyCount();
  }

  inline object_ref prop_name(QWidget * const w, int const i)
  {
    return jank::runtime::make_box(w->metaObject()->property(i).name());
  }

  /* How jank values map onto property i: "bool", "int", "real", "string",
   * "enum" or "flags" (written as key names), "text" (a date, time or URL, as a
   * string), or "other" for a type jank can't write. Read-only is "other". */
  inline object_ref prop_kind(QWidget * const w, int const i)
  {
    auto const p{ w->metaObject()->property(i) };
    char const *kind{ "other" };
    if(!p.isWritable())
      kind = "other";
    else if(p.isFlagType())
      kind = "flags";
    else if(p.isEnumType())
      kind = "enum";
    else
      switch(p.typeId())
      {
        case QMetaType::Bool:
          kind = "bool";
          break;
        case QMetaType::Int:
        case QMetaType::UInt:
        case QMetaType::LongLong:
        case QMetaType::ULongLong:
          kind = "int";
          break;
        case QMetaType::Double:
        case QMetaType::Float:
          kind = "real";
          break;
        case QMetaType::QString:
          kind = "string";
          break;
        case QMetaType::QDate:
        case QMetaType::QTime:
        case QMetaType::QDateTime:
        case QMetaType::QUrl:
          kind = "text";
          break;
        default:
          break;
      }
    return jank::runtime::make_box(kind);
  }

  /* Property `name` of `w`: as to_jank, but an enum or flags value as its key
   * names ("Horizontal", "AlignLeft|AlignTop"). nil when there is none. */
  inline object_ref read_prop(QWidget * const w, char const * const name)
  {
    auto const *meta{ w->metaObject() };
    auto const i{ meta->indexOfProperty(name) };
    if(i < 0)
      return jank::runtime::jank_nil;
    auto const p{ meta->property(i) };
    auto const v{ p.read(w) };
    if(p.isEnumType())
    {
      auto const e{ p.enumerator() };
      auto const n{ v.toInt() };
      return jank::runtime::make_box(
        (e.isFlag() ? e.valueToKeys(n) : QByteArray{ e.valueToKey(n) }).constData());
    }
    return to_jank(v);
  }

  /* Write property `name` without the write re-entering a handler. Qt converts
   * the value to the property's type, an enum's from its key names. False when
   * there is no such property or the value doesn't convert. */
  inline bool write_prop(QWidget * const w, char const * const name, QVariant const &v)
  {
    auto const *meta{ w->metaObject() };
    auto const i{ meta->indexOfProperty(name) };
    if(i < 0)
      return false;
    QSignalBlocker const block{ w };
    return meta->property(i).write(w, v);
  }

  inline bool write_bool(QWidget * const w, char const * const name, bool const v)
  {
    return write_prop(w, name, QVariant{ v });
  }

  inline bool write_int(QWidget * const w, char const * const name, long long const v)
  {
    return write_prop(w, name, QVariant{ v });
  }

  inline bool write_real(QWidget * const w, char const * const name, double const v)
  {
    return write_prop(w, name, QVariant{ v });
  }

  inline bool write_str(QWidget * const w, char const * const name, char const * const v)
  {
    return write_prop(w, name, QVariant{ qstr(v) });
  }

  inline int method_count(QWidget * const w)
  {
    return w->metaObject()->methodCount();
  }

  /* Method i's name when it is a signal, else nil. */
  inline object_ref signal_name(QWidget * const w, int const i)
  {
    auto const m{ w->metaObject()->method(i) };
    if(m.methodType() != QMetaMethod::Signal)
      return jank::runtime::jank_nil;
    return jank::runtime::make_box(m.name().constData());
  }

  /* Receives any signal of the widget it belongs to and dispatches it with its
   * first `nargs` arguments boxed, or all of them when nargs is negative. A
   * slot index past QObject's own methods names one of its connections: with
   * no receiver meta-object given, QMetaObject::connect delivers through
   * qt_metacall, which needs no moc. */
  class receiver final : public QObject
  {
  public:
    receiver(QWidget * const w, long long const wid)
      : QObject{ w }
      , wid{ wid }
    {
      setObjectName("_glimmer_receiver");
    }

    bool add(QWidget * const w, QMetaMethod const &signal, char const * const event, int const nargs)
    {
      auto const slot{ QObject::staticMetaObject.methodCount() + static_cast<int>(wired.size()) };
      wired.push_back({ signal, event, nargs });
      return static_cast<bool>(
        QMetaObject::connect(w, signal.methodIndex(), this, slot, Qt::DirectConnection));
    }

    int qt_metacall(QMetaObject::Call const call, int id, void ** const args) override
    {
      id = QObject::qt_metacall(call, id, args);
      if(id < 0 || call != QMetaObject::InvokeMetaMethod)
        return id;
      if(id < static_cast<int>(wired.size()))
        fire(wired[id], args);
      return -1;
    }

  private:
    struct connection
    {
      QMetaMethod signal;
      std::string event;
      int nargs;
    };

    void fire(connection const &c, void ** const args) const
    {
      guard([&] {
        using namespace jank::runtime;
        detail::native_persistent_vector boxed;
        auto const n{ c.nargs < 0 ? c.signal.parameterCount()
                                  : std::min(c.nargs, c.signal.parameterCount()) };
        for(int i{}; i < n; ++i)
          boxed = boxed.push_back(to_jank(QVariant{ c.signal.parameterMetaType(i), args[i + 1] }));
        call_var("glimmer-qt.widget",
                 "dispatch!",
                 make_box(wid),
                 make_box(c.event.c_str()),
                 make_box<obj::persistent_vector>(boxed));
      });
    }

    long long wid;
    std::vector<connection> wired;
  };

  /* Connect `w`'s signal named `signal` (the first, if it is overloaded) to
   * `event` of widget `wid`, passing on its first `nargs` arguments (all when
   * negative). False when it has no such signal. */
  inline bool connect_signal(QWidget * const w,
                             long long const wid,
                             char const * const signal,
                             char const * const event,
                             int const nargs)
  {
    auto const *meta{ w->metaObject() };
    for(int i{}; i < meta->methodCount(); ++i)
    {
      auto const m{ meta->method(i) };
      if(m.methodType() != QMetaMethod::Signal || m.name() != signal)
        continue;
      auto *r{ static_cast<receiver *>(
        w->findChild<QObject *>("_glimmer_receiver", Qt::FindDirectChildrenOnly)) };
      if(!r)
        r = new receiver{ w, wid };
      return r->add(w, m, event, nargs);
    }
    return false;
  }

  /* Delete a widget create_class made only to read its defaults. */
  inline void discard(QWidget * const w)
  {
    delete w;
  }
}
