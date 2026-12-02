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

  /* The :id of each child of container w, in the container's order. */
  inline object_ref child_ids(QWidget * const w)
  {
    using namespace jank::runtime;
    detail::native_persistent_vector ids;
    auto const add{ [&](QWidget * const c) {
      if(c) ids = ids.push_back(str(c->objectName()));
    } };
    if(auto * const t = qobject_cast<QTabWidget *>(w))
      for(int i{}; i < t->count(); ++i) add(t->widget(i));
    else if(auto * const s = qobject_cast<QSplitter *>(w))
      for(int i{}; i < s->count(); ++i) add(s->widget(i));
    else if(auto * const s = qobject_cast<QStackedWidget *>(w))
      for(int i{}; i < s->count(); ++i) add(s->widget(i));
    else if(auto * const f = qobject_cast<QFormLayout *>(any_layout(w)))
      for(int r{}; r < f->rowCount(); ++r)
      {
        if(auto * const item = f->itemAt(r, QFormLayout::FieldRole)) add(item->widget());
      }
    else if(auto * const l = any_layout(w))
      for(int i{}; i < l->count(); ++i) add(l->itemAt(i)->widget());
    return make_box<obj::persistent_vector>(ids);
  }

  /* Tabs' labels, or a form's, in order. */
  inline object_ref labels_of(QWidget * const w)
  {
    using namespace jank::runtime;
    detail::native_persistent_vector labels;
    if(auto * const t = qobject_cast<QTabWidget *>(w))
      for(int i{}; i < t->count(); ++i) labels = labels.push_back(str(t->tabText(i)));
    else if(auto * const f = qobject_cast<QFormLayout *>(any_layout(w)))
      for(int r{}; r < f->rowCount(); ++r)
      {
        auto * const item{ f->itemAt(r, QFormLayout::LabelRole) };
        auto * const label{ item ? qobject_cast<QLabel *>(item->widget()) : nullptr };
        labels = labels.push_back(label ? str(label->text()) : jank_nil);
      }
    return make_box<obj::persistent_vector>(labels);
  }

  /* [row column row-span column-span] of a widget in a grid, or nil. */
  inline object_ref cell_of(QWidget * const w)
  {
    using namespace jank::runtime;
    auto * const p{ w->parentWidget() };
    auto * const g{ p ? qobject_cast<QGridLayout *>(p->layout()) : nullptr };
    if(!g) return jank_nil;
    int r{}, c{}, rs{}, cs{};
    g->getItemPosition(g->indexOf(w), &r, &c, &rs, &cs);
    return make_box<obj::persistent_vector>(
      detail::native_persistent_vector{ make_box(r), make_box(c), make_box(rs), make_box(cs) });
  }

  /* [spacing left top right bottom] of a container's layout. */
  inline object_ref layout_metrics(QWidget * const w)
  {
    using namespace jank::runtime;
    auto * const l{ any_layout(w) };
    if(!l) return jank_nil;
    auto const m{ l->contentsMargins() };
    return make_box<obj::persistent_vector>(detail::native_persistent_vector{
      make_box(l->spacing()), make_box(m.left()), make_box(m.top()), make_box(m.right()),
      make_box(m.bottom()) });
  }

  inline int children_of(QWidget * const w)
  {
    auto * const l{ layout(w) };
    return l ? l->count() : 0;
  }
}
