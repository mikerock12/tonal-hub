#include "ThemeIcon.h"

#include <QBuffer>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QPainter>
#include <QPixmap>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <atomic>

#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace tonal::themeicon {
namespace {

constexpr int kSizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
const QString kHubIconKey = QStringLiteral("appearance/shortcutIcon");


#ifdef Q_OS_WIN
// ICO com uma imagem PNG por tamanho (aceito pelo Windows desde o Vista).
QByteArray icoFile(const QList<QImage> &list) {
  QList<QByteArray> pngs;
  for (const QImage &image : list) {
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.convertToFormat(QImage::Format_ARGB32).save(&buffer, "PNG");
    pngs << png;
  }
  QByteArray out;
  auto u16 = [&out](quint16 v) { out.append(char(v & 0xff)).append(char(v >> 8)); };
  auto u32 = [&out](quint32 v) { for (int i = 0; i < 4; ++i) out.append(char((v >> (8 * i)) & 0xff)); };
  u16(0); u16(1); u16(quint16(list.size()));
  quint32 offset = 6 + 16 * quint32(list.size());
  for (int i = 0; i < list.size(); ++i) {
    const int side = list[i].width();
    out.append(char(side >= 256 ? 0 : side)).append(char(side >= 256 ? 0 : list[i].height()));
    out.append(char(0)).append(char(0));
    u16(1); u16(32);
    u32(quint32(pngs[i].size())); u32(offset);
    offset += quint32(pngs[i].size());
  }
  for (const QByteArray &png : pngs) out.append(png);
  return out;
}

QString key(const QString &path) { return QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toLower(); }

QStringList shortcutFiles() {
  QStringList files;
  auto add = [&files](const QString &dir, bool recursive) {
    if (dir.isEmpty() || !QFileInfo(dir).isDir()) return;
    QDirIterator it(dir, {QStringLiteral("*.lnk")}, QDir::Files,
                    recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    while (it.hasNext()) files << it.next();
  };
  add(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation), true);
  add(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), false);
  const QString pinned = qEnvironmentVariable("APPDATA") + QStringLiteral("/Microsoft/Internet Explorer/Quick Launch/User Pinned");
  add(pinned + QStringLiteral("/TaskBar"), false);
  add(pinned + QStringLiteral("/StartMenu"), false);
  return files;
}

// Aponta o ícone do atalho para o .ico do tema, ou de volta ao .exe. Devolve true se gravou.
bool retarget(const QString &file, const QHash<QString, QString> &programs, const QString &icon) {
  IShellLinkW *link = nullptr;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void **>(&link))))
    return false;
  bool saved = false;
  IPersistFile *persist = nullptr;
  if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&persist)))) {
    const std::wstring path = QDir::toNativeSeparators(file).toStdWString();
    wchar_t target[MAX_PATH] = {};
    if (SUCCEEDED(persist->Load(path.c_str(), STGM_READ)) &&
        SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, 0)) && target[0]) {
      const QString exe = programs.value(key(QString::fromWCharArray(target)));
      if (!exe.isEmpty()) {
        wchar_t current[MAX_PATH] = {};
        int index = 0;
        link->GetIconLocation(current, MAX_PATH, &index);
        const QString now = QString::fromWCharArray(current);
        // Tonal Azul: ícone do próprio .exe (atalho sem ícone próprio também conta).
        const QString wanted = icon.isEmpty() ? exe : icon;
        const bool same = (now.isEmpty() && icon.isEmpty()) || (key(now) == key(wanted) && index == 0);
        if (!same) {
          const std::wstring location = QDir::toNativeSeparators(wanted).toStdWString();
          if (SUCCEEDED(link->SetIconLocation(location.c_str(), 0)) && SUCCEEDED(persist->Save(path.c_str(), TRUE))) {
            SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path.c_str(), nullptr);
            saved = true;
          }
        }
      }
    }
    persist->Release();
  }
  link->Release();
  return saved;
}
#endif

} // namespace

QList<QImage> images(const QVariantMap &theme) {
  QList<QImage> out;
  // Tema com ícone em imagem (Natal: círculo vermelho com gorro), o mesmo PNG do Android.
  const QString picture = theme.value(QStringLiteral("iconImage")).toString();
  if (!picture.isEmpty()) {
    const QImage source(QStringLiteral(":/themes/resources/") + picture);
    if (!source.isNull()) {
      for (int size : kSizes)
        out << source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      return out;
    }
  }
  // Mesmo desenho do ícone do Tonal (círculo e barras de som): círculo na cor de destaque do
  // tema e barras na cor de contraste. O Tonal Azul mantém as barras brancas do ícone original.
  const QColor accent(theme.value(QStringLiteral("accent"), QStringLiteral("#0d80bf")).toString());
  const bool original = theme.value(QStringLiteral("id")).toString() == QLatin1String("tonal");
  const QColor bars = original ? QColor(Qt::white) : QColor(theme.value(QStringLiteral("onAccent"), QStringLiteral("#000000")).toString());
  for (int size : kSizes) {
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 48.0, size / 48.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawEllipse(QRectF(0, 0, 48, 48));
    painter.setPen(QPen(bars, 3, Qt::SolidLine, Qt::RoundCap));
    const int lines[5][3] = {{12, 20, 28}, {18, 14, 34}, {24, 10, 38}, {30, 16, 32}, {36, 21, 27}};
    for (const auto &line : lines)
      painter.drawLine(QPointF(line[0], line[1]), QPointF(line[0], line[2]));
    painter.end();
    out << image;
  }
  return out;
}

QIcon icon(const QVariantMap &theme) {
  QIcon result;
  for (const QImage &image : images(theme))
    result.addPixmap(QPixmap::fromImage(image));
  return result;
}

void applyToShortcuts(const QVariantMap &theme, const QStringList &programs, bool rememberForHub) {
#ifdef Q_OS_WIN
  static std::atomic<int> latest{0};
  static QMutex serial;
  const int generation = ++latest;
  QThreadPool::globalInstance()->start([theme, programs, rememberForHub, generation] {
    QMutexLocker lock(&serial);
    if (generation != latest.load()) return; // outro tema escolhido depois: só ele vale
    const QString id = theme.value(QStringLiteral("id")).toString();
    QString icon;
    if (!id.isEmpty() && id != QLatin1String("tonal")) {
      const QByteArray bytes = icoFile(images(theme));
      const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Tonal/theme-icons");
      QDir().mkpath(dir);
      // Nome com o conteúdo: o cache de ícones do Windows guarda por caminho.
      icon = dir + QLatin1Char('/') + id + QLatin1Char('-') +
             QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(10)) + QStringLiteral(".ico");
      if (!QFileInfo::exists(icon)) {
        QSaveFile out(icon);
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
          return;
      }
    }
    QHash<QString, QString> targets;
    for (const QString &program : programs)
      if (QFileInfo::exists(program)) targets.insert(key(program), QDir::toNativeSeparators(QFileInfo(program).absoluteFilePath()));
    if (targets.isEmpty()) return;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool changed = false;
    for (const QString &file : shortcutFiles())
      changed = retarget(file, targets, icon) || changed;
    if (changed) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    if (SUCCEEDED(com)) CoUninitialize();
    if (rememberForHub) {
      QSettings settings(QStringLiteral("Tonal"), QStringLiteral("Tonal"));
      if (icon.isEmpty()) settings.remove(kHubIconKey);
      else settings.setValue(kHubIconKey, icon);
    }
  });
#else
  Q_UNUSED(theme) Q_UNUSED(programs) Q_UNUSED(rememberForHub)
#endif
}

QString savedShortcutIcon() {
  const QString file = QSettings(QStringLiteral("Tonal"), QStringLiteral("Tonal")).value(kHubIconKey).toString();
  return !file.isEmpty() && QFileInfo::exists(file) ? file : QString();
}

} // namespace tonal::themeicon
