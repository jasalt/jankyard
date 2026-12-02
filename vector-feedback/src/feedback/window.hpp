#pragma once
#include <QApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QThread>
#include <QWheelEvent>
#include <QWidget>
#include <cmath>
#include <deque>
#include <string>
#include <vector>
#include <algorithm>

namespace feedback {
inline void init() {
  static int argc = 1;
  static char name[] = "vector-feedback";
  static char *argv[] = {name, nullptr};
  static QApplication app(argc, argv);
}
struct Event { int kind; double dx = 0, dy = 0; };
class Window : public QWidget {
  // The Slipstream motif consists only of straight segments. Projecting their
  // endpoints avoids Qt's general projective path stroker at every trail age.
  std::vector<QLineF> source, projected;
  QPointF first, cursor;
  QImage image;
  QPainter ink;
  QTransform view;
  QElapsedTimer clock, sampleClock, benchmarkClock, frameClock;
  quint64 produced = 0, lastPainted = 0, sampleFrames = 0;
  double fps = 0;
  QPointF previous;
  std::deque<Event> events;
  double scale() const { return std::min(width()/3.2, height()/2.0); }
public:
  Window() {
    resize(1152,720);
    setWindowTitle("Picture Plane — Slipstream vector feedback");
    clock.start();
  }
  void move(double x,double y) { first = cursor = QPointF(x,y); }
  void line(double x,double y) { QPointF next(x,y); source.emplace_back(cursor,next); cursor = next; }
  void closeContour() { line(first.x(),first.y()); }
  Event pop() {
    if(events.empty()) return {0};
    auto e = events.front(); events.pop_front(); return e;
  }
  void startFrame() { frameClock.start(); }
  void paceFrame() const {
    const auto remaining = 1000000000LL / 60 - frameClock.nsecsElapsed();
    if (remaining > 0) QThread::usleep(static_cast<unsigned long>(remaining / 1000));
  }
  void startBenchmark() { benchmarkClock.start(); }
  double benchmarkFps(int frames) const { return frames * 1e9 / benchmarkClock.nsecsElapsed(); }
  double elapsed() {
    const double seconds = clock.nsecsElapsed() * 1e-9;
    clock.restart();
    return seconds;
  }
  void begin() {
    if(image.size()!=size()) image=QImage(size(),QImage::Format_RGB32);
    image.fill(QColor(2,3,6));
    ink.begin(&image);
    ink.setRenderHint(QPainter::Antialiasing);
    ink.setCompositionMode(QPainter::CompositionMode_Plus);
    view=QTransform(scale(),0,0,-scale(),width()/2.,height()/2.);
  }
  void layer(int age,double time,double a,double b,double c,double d,double e,double f,
             double g,double h,double i) {
    QTransform transform = QTransform(a,d,g,b,e,h,c,f,i)*view;
    const double phase=age*0.13+time*0.12, gain=1.224*std::pow(0.955,age);
    auto light=[&](double k){return 1.-std::exp(-gain*(0.55+0.45*std::cos(phase+k)));};
    // Approximate projected stroke width by the area scale at the origin.
    const double width = std::abs(i) < 1e-6 ? 8.0 :
      .003 * std::sqrt(std::abs(transform.determinant() / (i*i*i)));
    ink.setPen(QPen(QColor::fromRgbF(light(0),light(2.1),light(4.2)), std::clamp(width,.01,8.0)));
    projected.clear();
    for (const auto &line : source) {
      // Qt clips segments crossing the projective horizon in map(QPainterPath),
      // unlike map(QLineF). Fall back only for those exceptional segments.
      if (g*line.x1()+h*line.y1()+i <= 1e-6 || g*line.x2()+h*line.y2()+i <= 1e-6) {
        QPainterPath clipped(line.p1()); clipped.lineTo(line.p2());
        ink.drawPath(transform.map(clipped));
      } else projected.push_back(transform.map(line));
    }
    ink.drawLines(projected.data(), static_cast<int>(projected.size()));
  }
  void finish(bool paused,int tail,double zoom,double roll,double yaw,double pitch) {
    ink.setTransform(view); ink.setCompositionMode(QPainter::CompositionMode_SourceOver);
    ink.fillRect(QRectF(-1.6,-1,3.2,0.23),QColor(2,5,8,247));
    ink.resetTransform();
    auto label=[&](double x,double y,double size,QColor color,QString text){
      QFont font("monospace"); font.setPixelSize(std::max(1,int(size*scale())));
      ink.setFont(font); ink.setPen(color); ink.drawText(view.map(QPointF(x,y)),text);
    };
    label(-1.49,.88,.052,{166,214,242},"PICTURE PLANE / VECTOR FEEDBACK");
    label(.92,.88,.041,{90,255,190},QString("%1 / %2 FPS").arg(paused ? "PAUSED" : "LIVE")
          .arg(fps > 0 ? QString::number(fps,'f',1) : QStringLiteral("--")));
    label(-1.49,-.855,.037,{191,217,230},"LEFT DRAG pan   RIGHT DRAG yaw/pitch   MIDDLE DRAG roll   WHEEL dolly");
    label(-1.49,-.935,.035,{102,153,179},QString("SPACE pause  R reset  +/- tail %1   zoom %2  roll %3  yaw %4  pitch %5")
          .arg(tail).arg(zoom,0,'f',3).arg(roll*57.2958,0,'f',1).arg(yaw*57.2958,0,'f',1).arg(pitch*57.2958,0,'f',1));
    ink.end(); ++produced; update();
  }
  bool capture(std::string path) const { return image.save(QString::fromStdString(path),"PPM"); }
protected:
  void paintEvent(QPaintEvent*) override {
    QPainter(this).drawImage(0,0,image);
    if (lastPainted == produced) return; // expose/repaint of the same frame
    lastPainted = produced;
    if (!sampleClock.isValid()) { sampleClock.start(); return; }
    ++sampleFrames;
    const auto ns = sampleClock.nsecsElapsed();
    if (ns >= 500000000) {
      fps = sampleFrames * 1e9 / ns;
      sampleClock.restart(); sampleFrames = 0;
    }
  }
  void keyPressEvent(QKeyEvent* e) override {
    if(e->isAutoRepeat()) return;
    switch(e->key()) {
      case Qt::Key_Escape: close(); break;
      case Qt::Key_Space: events.push_back({1}); break;
      case Qt::Key_R: events.push_back({2}); break;
      case Qt::Key_Plus: case Qt::Key_Equal: events.push_back({3}); break;
      case Qt::Key_Minus: events.push_back({4}); break;
    }
  }
  void mousePressEvent(QMouseEvent* e) override { previous=e->position(); }
  void mouseMoveEvent(QMouseEvent* e) override {
    auto d=(e->position()-previous)/scale(); previous=e->position();
    for(auto [button,kind]: {std::pair{Qt::LeftButton,5}, {Qt::RightButton,6}, {Qt::MiddleButton,7}})
      if(e->buttons() & button) events.push_back({kind,d.x(),-d.y()});
  }
  void wheelEvent(QWheelEvent* e) override { events.push_back({8,0,e->angleDelta().y()/120.}); }
};
}
