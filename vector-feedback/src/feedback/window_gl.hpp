#pragma once

// Slipstream GL renderer for the Jank port: renders the picture-plane atlas
// through the upstream Slug core fragment shader (band indirection + curve
// texture coverage) with a Jank-authored effect hook. Mirrors window.hpp's
// Qt event/timing surface; geometry and textures come straight from the
// slughorn::Atlas the Jank process already owns.
#include <QApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QtOpenGL/QOpenGLFunctions_3_3_Core>
#include <QtOpenGL/QOpenGLVersionFunctionsFactory>
#include <QtOpenGLWidgets/QOpenGLWidget>
#include <QPainter>
#include <QSurfaceFormat>
#include <QThread>
#include <QWheelEvent>
#include <QWidget>
#include <slughorn/slughorn.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

namespace feedback::gl {

inline void init() {
  // A 3.3 core context must be requested before QApplication exists.
  QSurfaceFormat format;
  format.setVersion(3, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  format.setDepthBufferSize(0);
  format.setStencilBufferSize(0);
  QSurfaceFormat::setDefaultFormat(format);
  static int argc = 1;
  static char name[] = "vector-feedback";
  static char *argv[] = {name, nullptr};
  static QApplication app(argc, argv);
}

struct Event { int kind; double dx = 0, dy = 0; };

class Window : public QOpenGLWidget {
  slughorn::Atlas *atlas = nullptr;
  std::string fragmentSource; // composed in Jank: core + declarations + hook
  int declaredTail = 0;
  QOpenGLFunctions_3_3_Core *f = nullptr;
  GLuint program = 0, vao = 0, vbo = 0, ebo = 0, texCurve = 0, texBand = 0;
  GLsizei indexCount = 0;
  int textureWidth = 0;
  GLint uMvp = -1, uDecay = -1, uTime = -1;
  std::vector<GLint> uFrames;
  static constexpr int kMaxTail = 78;
  std::vector<float> frameMatrices; // column-major, 9 * kMaxTail
  double decayValue = 1.0, timeValue = 0.0;
  int tailLength = 0;
  bool paused = false;
  double zoom = 1, roll = 0, yaw = 0, pitch = 0;
  QElapsedTimer clock, sampleClock, benchmarkClock, frameClock;
  quint64 produced = 0, sampleFrames = 0;
  double fps = 0;
  QPointF previous;
  std::deque<Event> events;

  static constexpr const char *k_VertSrc = R"(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec4 a_emCoord;
layout(location = 3) in vec4 a_bandTransform;
layout(location = 4) in vec4 a_shapeData;
layout(location = 5) in float a_effectId;
uniform mat4 u_mvp;
out vec2 v_emCoord;
out vec4 v_color;
flat out vec4 v_bandTransform;
flat out vec4 v_shapeData;
void main() {
  v_emCoord = a_emCoord.xy;
  v_color = a_color;
  v_bandTransform = a_bandTransform;
  v_shapeData = a_shapeData;
  gl_Position = u_mvp * vec4(a_position, 1.0);
}
)";

  // The Jank hook owns everything between the varyings and this main.
  static constexpr const char *k_FragMain = R"(
void main() {
  vec2 emsPerPixel = fwidth(v_emCoord);
  float fill = slug_Render(v_emCoord, 1.0 / emsPerPixel, v_bandTransform,
                           ivec2(v_shapeData.xy), ivec2(v_shapeData.zw));
  vec4 color = slipstream_fragment(v_color, fill, -1.0, v_emCoord, 1.0);
  if(color.a < 0.001) discard;
  fragColor = vec4(color.rgb * color.a, color.a);
}
)";

  static void fail(const char *stage, const char *log) {
    std::fprintf(stderr, "%s failed:\n%s\n", stage, log);
    std::exit(1);
  }

  GLuint compile(GLenum type, const std::string &src) {
    GLuint s = f->glCreateShader(type);
    const char *body = src.c_str();
    f->glShaderSource(s, 1, &body, nullptr);
    f->glCompileShader(s);
    GLint ok = 0;
    f->glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok) {
      char log[4096];
      f->glGetShaderInfoLog(s, sizeof log, nullptr, log);
      fail("shader compile", log);
    }
    return s;
  }

  GLuint uploadTexture(const slughorn::Atlas::TextureData &td) {
    GLuint tex = 0;
    f->glGenTextures(1, &tex);
    f->glBindTexture(GL_TEXTURE_2D, tex);
    // Slug textures are fetched with texelFetch: no filtering, no wrap.
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    using Format = slughorn::Atlas::TextureData::Format;
    if(td.format == Format::RGBA32F) {
      f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, (GLsizei)td.width, (GLsizei)td.height,
                      0, GL_RGBA, GL_FLOAT, td.bytes.data());
    } else if(td.format == Format::RGBA16F) {
      // Bytes are already packed as half floats; GL_HALF_FLOAT uploads them
      // as-is rather than converting from float.
      f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)td.width, (GLsizei)td.height,
                      0, GL_RGBA, GL_HALF_FLOAT, td.bytes.data());
    } else if(td.format == Format::RG16UI) {
      f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, (GLsizei)td.width, (GLsizei)td.height,
                      0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, td.bytes.data());
    } else if(td.format == Format::RGBA16UI) {
      f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, (GLsizei)td.width, (GLsizei)td.height,
                      0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, td.bytes.data());
    } else {
      fail("texture upload", "unsupported Slug texture format");
    }
    f->glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
  }

  // Upstream mesh layout: one quad per layer, 20 floats per vertex.
  void buildGeometry() {
    auto shape = atlas->getShape(slughorn::Key("plane"));
    if(!shape) fail("mesh", "shape 'plane' is missing from the atlas");
    const slughorn::Transform transform{-1.6f, -1.0f, 0.0f};
    const auto q = shape->computeQuad(transform, 1.0f);
    constexpr float expansion = 0.01f;
    const float e = expansion;
    const float x0 = q.x0 - e, y0 = q.y0 - e;
    const float x1 = q.x1 + e, y1 = q.y1 + e;
    const float em_x0 = shape->bearing.x - expansion;
    const float em_y0 = shape->bearing.y - shape->height - expansion;
    const float em_x1 = shape->bearing.x + shape->width + expansion;
    const float em_y1 = shape->bearing.y + expansion;
    const float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float positions[4][3] = {
      {x0, y0, 0.0f}, {x1, y0, 0.0f}, {x1, y1, 0.0f}, {x0, y1, 0.0f}
    };
    const float emCoords[4][4] = {
      {em_x0, em_y0, 0.0f, 0.0f}, {em_x1, em_y0, 1.0f, 0.0f},
      {em_x1, em_y1, 1.0f, 1.0f}, {em_x0, em_y1, 0.0f, 1.0f}
    };
    float vertices[4][20];
    for(int corner = 0; corner < 4; ++corner) {
      float *v = vertices[corner];
      std::memcpy(v, positions[corner], sizeof positions[corner]);
      std::memcpy(v + 3, color, sizeof color);
      std::memcpy(v + 7, emCoords[corner], sizeof emCoords[corner]);
      v[11] = shape->bandScaleX; v[12] = shape->bandScaleY;
      v[13] = shape->bandOffsetX; v[14] = shape->bandOffsetY;
      v[15] = (float)shape->bandTexX; v[16] = (float)shape->bandTexY;
      v[17] = (float)shape->bandMaxX; v[18] = (float)shape->bandMaxY;
      v[19] = 1.0f; // effect id: the picture-plane coverage hook
    }
    const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
    indexCount = 6;

    f->glGenVertexArrays(1, &vao);
    f->glGenBuffers(1, &vbo);
    f->glGenBuffers(1, &ebo);
    f->glBindVertexArray(vao);
    f->glBindBuffer(GL_ARRAY_BUFFER, vbo);
    f->glBufferData(GL_ARRAY_BUFFER, sizeof vertices, vertices, GL_STATIC_DRAW);
    f->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    f->glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof indices, indices, GL_STATIC_DRAW);
    const GLsizei stride = 20 * sizeof(float);
    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)0);
    f->glEnableVertexAttribArray(1);
    f->glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (void *)(3 * sizeof(float)));
    f->glEnableVertexAttribArray(2);
    f->glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void *)(7 * sizeof(float)));
    f->glEnableVertexAttribArray(3);
    f->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void *)(11 * sizeof(float)));
    f->glEnableVertexAttribArray(4);
    f->glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, (void *)(15 * sizeof(float)));
    f->glEnableVertexAttribArray(5);
    f->glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride, (void *)(19 * sizeof(float)));
    f->glBindVertexArray(0);
  }

  void rebuildProgram() {
    if(program) f->glDeleteProgram(program);
    const GLuint vert = compile(GL_VERTEX_SHADER, k_VertSrc);
    const GLuint frag = compile(GL_FRAGMENT_SHADER, fragmentSource + k_FragMain);
    const GLuint linked = f->glCreateProgram();
    f->glAttachShader(linked, vert);
    f->glAttachShader(linked, frag);
    f->glLinkProgram(linked);
    f->glDeleteShader(vert);
    f->glDeleteShader(frag);
    GLint ok = 0;
    f->glGetProgramiv(linked, GL_LINK_STATUS, &ok);
    if(!ok) {
      char log[4096];
      f->glGetProgramInfoLog(linked, sizeof log, nullptr, log);
      fail("program link", log);
    }
    program = linked;
    f->glUseProgram(program);
    f->glUniform1i(f->glGetUniformLocation(program, "u_curveTexture"), 0);
    f->glUniform1i(f->glGetUniformLocation(program, "u_bandTexture"), 1);
    f->glUniform1i(f->glGetUniformLocation(program, "u_textureWidth"), textureWidth);
    uMvp = f->glGetUniformLocation(program, "u_mvp");
    uDecay = f->glGetUniformLocation(program, "u_decay");
    uTime = f->glGetUniformLocation(program, "u_time");
    uFrames.resize(declaredTail);
    for(int i = 0; i < declaredTail; ++i)
      uFrames[i] = f->glGetUniformLocation(program, ("u_frame" + std::to_string(i)).c_str());
  }

public:
  Window(slughorn::Atlas &source, const std::string &fragment, int tail)
      : atlas(&source), fragmentSource(fragment), declaredTail(tail),
        frameMatrices(9 * kMaxTail, 0.0f) {
    resize(1152, 720);
    setWindowTitle("Picture Plane — Slipstream vector feedback (GL)");
    clock.start();
  }

  // The Jank process owns the atlas; the window only borrows it.
  int tailUniforms() const { return declaredTail; }

  void setFragment(const std::string &fragment, int tail) {
    if(context()) {
      makeCurrent();
      fragmentSource = fragment;
      declaredTail = tail;
      rebuildProgram();
      doneCurrent();
    } else {
      fragmentSource = fragment;
      declaredTail = tail;
    }
  }

  // One column-major history matrix, exactly as upstream's visuals lay it out.
  void setFrame(int index, double a, double b, double c, double d, double e,
                double f, double g, double h, double i) {
    if(index < 0 || index >= kMaxTail) return;
    float *m = frameMatrices.data() + 9 * index;
    m[0] = (float)a; m[1] = (float)b; m[2] = (float)c;
    m[3] = (float)d; m[4] = (float)e; m[5] = (float)f;
    m[6] = (float)g; m[7] = (float)h; m[8] = (float)i;
  }

  void frame(double time, double decay, int tail, bool pausedFlag,
             double zoomValue, double rollValue, double yawValue, double pitchValue) {
    timeValue = time;
    decayValue = decay;
    tailLength = tail;
    paused = pausedFlag;
    zoom = zoomValue; roll = rollValue; yaw = yawValue; pitch = pitchValue;
    update();
  }

  void startFrame() { frameClock.start(); }
  void paceFrame() const {
    const auto remaining = 1000000000LL / 60 - frameClock.nsecsElapsed();
    if(remaining > 0) QThread::usleep(static_cast<unsigned long>(remaining / 1000));
  }
  void startBenchmark() { benchmarkClock.start(); }
  double benchmarkFps(int frames) const { return frames * 1e9 / benchmarkClock.nsecsElapsed(); }
  double elapsed() {
    const double seconds = clock.nsecsElapsed() * 1e-9;
    clock.restart();
    return seconds;
  }
  Event pop() {
    if(events.empty()) return {0};
    auto e = events.front(); events.pop_front();
    return e;
  }
  bool capture(const std::string &path) {
    return grabFramebuffer().save(QString::fromStdString(path), "PPM");
  }

protected:
  void initializeGL() override {
    f = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context());
    if(!f) fail("context", "OpenGL 3.3 core is not available");
    const auto band = atlas->getBandTextureData();
    textureWidth = (int)band.width;
    texCurve = uploadTexture(atlas->getCurveTextureData());
    texBand = uploadTexture(band);
    buildGeometry();
    rebuildProgram();
    // Surface the actual GL vendor/renderer: a software fallback (llvmpipe)
    // makes the per-tail fragment hook unusably slow, unlike a real GPU.
    {
      const char *renderer = (const char *)f->glGetString(GL_RENDERER);
      std::fprintf(stderr, "feedback GL renderer: %s\n", renderer ? renderer : "unknown");
    }
  }

  void paintGL() override {
    const double s = std::min(width() / 3.2, height() / 2.0);
    const int w = int(3.2 * s), h = int(2.0 * s);
    f->glViewport((width() - w) / 2, (height() - h) / 2, w, h);
    f->glClearColor(0.006f, 0.012f, 0.024f, 1.0f);
    f->glDisable(GL_BLEND); // the hook emits opaque background + light
    f->glClear(GL_COLOR_BUFFER_BIT);
    f->glUseProgram(program);
    // Orthographic [-1.6,1.6] x [-1,1], column-major.
    static const GLfloat mvp[16] = {0.625f, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
    f->glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp);
    f->glUniform1f(uDecay, (GLfloat)decayValue);
    f->glUniform1f(uTime, (GLfloat)timeValue);
    for(int i = 0; i < declaredTail && i < (int)uFrames.size(); ++i)
      if(uFrames[i] >= 0)
        f->glUniformMatrix3fv(uFrames[i], 1, GL_FALSE, frameMatrices.data() + 9 * i);
    f->glActiveTexture(GL_TEXTURE0);
    f->glBindTexture(GL_TEXTURE_2D, texCurve);
    f->glActiveTexture(GL_TEXTURE1);
    f->glBindTexture(GL_TEXTURE_2D, texBand);
    f->glBindVertexArray(vao);
    f->glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, nullptr);
    f->glBindVertexArray(0);

    // HUD over the GL frame, mirroring the raster window's readout.
    QPainter hud(this);
    hud.setRenderHint(QPainter::Antialiasing);
    auto label = [&](double x, double y, double size, QColor color, const QString &text) {
      QFont font("monospace");
      font.setPixelSize(std::max(1, int(size * s)));
      hud.setFont(font);
      hud.setPen(color);
      const QPointF at(s * x + width() / 2.0, -s * y + height() / 2.0);
      hud.drawText(at, text);
    };
    label(-1.49, .88, .052, {166, 214, 242}, "PICTURE PLANE / VECTOR FEEDBACK");
    label(.92, .88, .041, {90, 255, 190},
          QString("%1 / %2 FPS").arg(paused ? "PAUSED" : "LIVE")
              .arg(fps > 0 ? QString::number(fps, 'f', 1) : QStringLiteral("--")));
    label(-1.49, -.855, .037, {191, 217, 230},
          "LEFT DRAG pan   RIGHT DRAG yaw/pitch   MIDDLE DRAG roll   WHEEL dolly");
    label(-1.49, -.935, .035, {102, 153, 179},
          QString("SPACE pause  R reset  +/- tail %1   zoom %2   roll %3   yaw %4   pitch %5")
              .arg(tailLength)
              .arg(zoom, 0, 'f', 3)
              .arg(roll * 57.2958, 0, 'f', 1)
              .arg(yaw * 57.2958, 0, 'f', 1)
              .arg(pitch * 57.2958, 0, 'f', 1));
    hud.end();
    ++produced;
    if(sampleClock.isValid()) {
      ++sampleFrames;
      const auto ns = sampleClock.nsecsElapsed();
      if(ns >= 500000000) {
        fps = sampleFrames * 1e9 / ns;
        sampleClock.restart();
        sampleFrames = 0;
      }
    } else sampleClock.start();
  }

  void keyPressEvent(QKeyEvent *e) override {
    if(e->isAutoRepeat()) return;
    switch(e->key()) {
      case Qt::Key_Escape: close(); break;
      case Qt::Key_Space: events.push_back({1}); break;
      case Qt::Key_R: events.push_back({2}); break;
      case Qt::Key_Plus: case Qt::Key_Equal: events.push_back({3}); break;
      case Qt::Key_Minus: events.push_back({4}); break;
    }
  }
  void mousePressEvent(QMouseEvent *e) override { previous = e->position(); }
  void mouseMoveEvent(QMouseEvent *e) override {
    auto d = (e->position() - previous) / (s());
    previous = e->position();
    for(auto [button, kind] : {std::pair{Qt::LeftButton, 5}, {Qt::RightButton, 6}, {Qt::MiddleButton, 7}})
      if(e->buttons() & button) events.push_back({kind, d.x(), -d.y()});
  }
  void wheelEvent(QWheelEvent *e) override { events.push_back({8, 0, e->angleDelta().y() / 120.}); }

private:
  double s() const { return std::min(width() / 3.2, height() / 2.0); }
};

}
