#include "GraphicsSafety.h"
#include <QTemporaryDir>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed: %s\n", #x); return 1; } } while (false)

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QTemporaryDir root;
  CHECK(root.isValid());
  qputenv("LOCALAPPDATA", root.path().toUtf8());
  auto reset = [] { qunsetenv("QT_QUICK_BACKEND"); qunsetenv("QSG_RHI_BACKEND"); };
  reset();
  const auto path = root.filePath("Tonal/graphics/Test.txt");
  auto read = [&] {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
  };
  auto save = [&](const QByteArray &data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
  };
  using tonal::GraphicsSafety;
  { GraphicsSafety secondary("Test"); }
  CHECK(!QFile::exists(path));
  CHECK(save("software 0 1 opengl-crash 123"));
  QByteArray pending;
  {
    GraphicsSafety primary("Test");
    CHECK(!primary.fallback());
    primary.beginWindow();
    pending = read();
    CHECK(pending.startsWith("auto 1 "));
    { GraphicsSafety other("Test"); }
    CHECK(read() == pending);
  }
  reset();
  const auto clean = read();
  CHECK(clean.startsWith("auto 0 "));
  { GraphicsSafety other("Test"); }
  CHECK(read() == clean);
  CHECK(save(pending));
  {
    GraphicsSafety gl("Test");
    CHECK(gl.backend() == "opengl" && gl.noticePending());
    gl.beginWindow();
    pending = read();
    CHECK(pending.startsWith("opengl 1 "));
  }
  reset();
  CHECK(save(pending));
  {
    GraphicsSafety sw("Test");
    CHECK(sw.backend() == "software" && sw.noticePending());
    sw.beginWindow();
    sw.retryDirectX();
    sw.dismissNotice();
  }
  CHECK(read().startsWith("auto 0 "));
  reset();
  CHECK(save(pending));
  qputenv("QT_QUICK_BACKEND","software");
  { GraphicsSafety external("Test"); external.beginWindow(); }
  CHECK(read() == pending);
  return 0;
}
