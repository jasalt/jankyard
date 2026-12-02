#pragma once
#include <cmath>
#include <algorithm>
namespace plane {
struct State {
  double history[78][9], camera[9], x,y,zoom,roll,yaw,pitch,pending,time;
  int count,head,tail; bool paused;
};
inline State *s;
// Scalar inputs and indexed accessors for the Jank C++ interop ABI.
inline int action; inline double dx,dy,dt;
inline double &matrix(int i){return s->camera[i];}
inline double &cell(int row,int i){return s->history[row][i];}
inline double clamp(double x,double lo,double hi){return std::clamp(x,lo,hi);}
}
