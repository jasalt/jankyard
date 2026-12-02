#include "bindings.hpp"
#include <gc.h>
using plane::s;
// Wasm exports call generated Jank arities directly; JavaScript only reads results.
extern "C" {
void control(int action, double dx, double dy) {
  s.action = action; s.dx = dx; s.dy = dy;
  CONTROL({});
}
void reset() {
  static bool ready;
  if(!ready) { GC_INIT(); jank_init_literals(); ready = true; }
  control(2, 0, 0);
}
int advance(double dt) { s.dt = dt; ADVANCE({}); return s.count; }
int origin() { return s.head; }
int depth() { return s.tail; }
int isPaused() { return s.paused; }
double seconds() { return s.time; }
double *matrices() { return s.history[0]; }
void collect() { GC_gcollect(); }
}
