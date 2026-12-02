/* Freestanding wasm32 counterpart of feedback.model. No allocator, WASI or GC.
 * JS supplies only libm sin/cos. The browser reads the contiguous matrix history
 * once per draw; no JS/Wasm calls inside the segment loop. */
extern double sin(double), cos(double);
static double history[78][9], pending, time_s;
static double x, y, zoom, roll, yaw, pitch;
static int tail, count, paused, origin;
static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
#define API(name) __attribute__((export_name(#name)))
API(reset) void reset(void) {
  x=.008; y=0; zoom=.965; roll=.025; yaw=.012; pitch=-.008;
  pending=time_s=0; count=paused=origin=0; tail=48;
}
API(control) void control(int action, double dx, double dy) {
  switch(action) {
    case 1: paused=!paused; break;
    case 2: reset(); break;
    case 3: case 4:
      tail=clamp(tail+(action==3?10:-10),8,78);
      if(count>tail) count=tail;
      break;
    case 5: x=clamp(x+.12*dx,-.15,.15); y=clamp(y+.12*dy,-.15,.15); break;
    case 6: yaw=clamp(yaw+.3*dx,-.35,.35); pitch=clamp(pitch-.3*dy,-.35,.35); break;
    case 7: roll=clamp(roll+.3*dx,-.3,.3); break;
    case 8: zoom=clamp(zoom+.008*dy,.8,1.08); break;
  }
}
API(advance) int advance(double dt) {
  const double tick=1./60.;
  if(paused) return count;
  pending+=clamp(dt,0,.1);
  if(pending<tick) return count;
  double cr=cos(roll), sr=sin(roll), cy=cos(yaw), sy=sin(yaw), cp=cos(pitch), sp=sin(pitch);
  double g=-sy/2.5,h=cy*sp/2.5;
  double m[]={zoom*cr*cy+x*g,zoom*(cr*sy*sp-sr*cp)+x*h,x,
              zoom*sr*cy+y*g,zoom*(sr*sy*sp+cr*cp)+y*h,y,g,h,1};
  while(pending>=tick) {
    pending-=tick; time_s+=tick;
    if(count<tail) ++count;
    origin=(origin==0?77:origin-1);
    for(int i=0;i<9;i++) history[origin][i]=(i%4==0);
    for(int age=1;age<count;age++) {
      int slot=origin+age; if(slot>=78)slot-=78;
      double *dst=history[slot], b[9];
      for(int i=0;i<9;i++)b[i]=dst[i];
      for(int r=0;r<3;r++)for(int c=0;c<3;c++)
        dst[3*r+c]=m[3*r]*b[c]+m[3*r+1]*b[3+c]+m[3*r+2]*b[6+c];
    }
  }
  return count;
}
API(origin) int origin_slot(void) { return origin; }
API(matrices) const double *matrices(void) { return history[0]; }
API(seconds) double seconds(void) { return time_s; }
API(depth) int depth(void) { return tail; }
API(isPaused) int isPaused(void) { return paused; }
