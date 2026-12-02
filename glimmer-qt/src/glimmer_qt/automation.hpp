#pragma once

/* Automation, for smoke tests and the REPL: find widgets by objectName (the :id
 * prop) and act as a user would, so the change goes through the same signals.
 * Included by glimmer-qt.automation only. */

#include <QAbstractButton>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMetaProperty>
#include <QProgressBar>
#include <QSlider>

#include "glimmer_qt/bridge.hpp"

namespace glimmer_qt
{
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

  /* Write property `name` as a user would: its change signals fire. */
  inline bool user_write(QWidget * const w, char const * const name, QVariant const &v)
  {
    auto const i{ w->metaObject()->indexOfProperty(name) };
    return i >= 0 && w->metaObject()->property(i).write(w, v);
  }

  inline bool user_write_int(QWidget * const w, char const * const name, long long const v)
  {
    return user_write(w, name, QVariant{ v });
  }

  inline bool user_write_str(QWidget * const w, char const * const name, char const * const v)
  {
    return user_write(w, name, QVariant{ qstr(v) });
  }

  inline int children_of(QWidget * const w)
  {
    auto * const l{ layout(w) };
    return l ? l->count() : 0;
  }
}
