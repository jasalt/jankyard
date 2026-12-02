#pragma once
#include <raylib.h>
// Pointer-free game state owned by flappy_bird.jank. No GC roots are needed.
namespace game {
struct State {
  double y, vy, x[3];
  int score, gap[3];
  bool over, scored[3];
};
inline State g;
}
