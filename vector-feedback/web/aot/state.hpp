#pragma once
#include <algorithm>
#include <cmath>
// Pointer-free model storage shared by generated Jank and the Wasm exports.
namespace plane {
struct State {
  double history[78][9], camera[9], x, y, zoom, roll, yaw, pitch, pending, time, dx, dy, dt;
  int count, head, tail, action;
  bool paused;
};
inline State s;
}
