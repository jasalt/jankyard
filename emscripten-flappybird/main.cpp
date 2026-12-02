#include "bindings.hpp"
#include <emscripten.h>
#include <gc.h>
using game::g;
// Raylib's browser loop calls the generated Jank arities directly.
static void frame() { FRAME({}); }
int main() {
  GC_INIT();
  jank_init_literals();
  INIT({});
  emscripten_set_main_loop(frame, 0, false);
}
// Read-only probes for the browser test.
extern "C" {
EMSCRIPTEN_KEEPALIVE int score() { return g.score; }
EMSCRIPTEN_KEEPALIVE int over() { return g.over; }
EMSCRIPTEN_KEEPALIVE double bird_y() { return g.y; }
EMSCRIPTEN_KEEPALIVE double pipe_x(int i) { return g.x[i]; }
EMSCRIPTEN_KEEPALIVE int pipe_gap(int i) { return g.gap[i]; }
}
