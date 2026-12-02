#include "bindings.hpp"
#include <state.hpp>
#include <gc.h>
#include <new>
using namespace plane;
// Direct arity ABI: no fake Vars, namespace initializer or JS model.
static R self{_jank_null{}};
extern "C" {
void reset() {
  if(!s) {
    GC_INIT(); init_literals(); GC_add_roots(&s,&s+1);
    s=new(GC_malloc_atomic(sizeof(State))) State{};
  }
  RESET(self);
}
void control(int a,double x,double y){action=a;dx=x;dy=y;CONTROL(self);}
int advance(double elapsed){dt=elapsed;ADVANCE(self);return s->count;}
int origin(){return s->head;}
int depth(){return s->tail;}
int isPaused(){return s->paused;}
double seconds(){return s->time;}
double *matrices(){return s->history[0];}
void collect(){GC_gcollect();}
}
