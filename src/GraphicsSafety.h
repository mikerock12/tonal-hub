#pragma once
// A escolha do backend precisa preceder QGuiApplication. Só a instância
// principal arma o marcador, imediatamente antes de carregar a janela.
// Uma interrupção é indício para testar outro backend, não diagnóstico do driver.
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QString>
#include <QSaveFile>
#include <memory>
#ifdef _WIN32
#include <windows.h>
#endif

namespace tonal {

class GraphicsSafety : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString backend READ backend CONSTANT)
  Q_PROPERTY(QString reason READ reason CONSTANT)
  Q_PROPERTY(bool fallback READ fallback CONSTANT)
  Q_PROPERTY(QString title READ title CONSTANT)
  Q_PROPERTY(QString message READ message CONSTANT)
  Q_PROPERTY(QString adapter READ adapter CONSTANT)
  Q_PROPERTY(QString activeApi READ activeApi NOTIFY activeApiChanged)
  Q_PROPERTY(bool noticePending READ noticePending NOTIFY noticeChanged)
  Q_PROPERTY(QString logPath READ logPath CONSTANT)

public:
  // Chamar antes de criar o QGuiApplication.
  explicit GraphicsSafety(const char *program) : m_program(QString::fromLatin1(program)) {
    m_adapter = detectAdapter();
    if (qEnvironmentVariableIsSet("QSG_RHI_BACKEND") || qEnvironmentVariableIsSet("QT_QUICK_BACKEND")) {
      m_reason = QStringLiteral("external");
      return;
    }
    const QString base = qEnvironmentVariable("LOCALAPPDATA");
    if (base.isEmpty())
      return;
    const QString dir = base + QStringLiteral("/Tonal/graphics");
    QDir().mkpath(dir);
    m_path = dir + QLatin1Char('/') + m_program + QStringLiteral(".txt");
    m_logPath = dir + QLatin1Char('/') + m_program + QStringLiteral(".log");
    QString backend = QStringLiteral("auto"), reason;
    bool pending = false, dismissed = false;
    QFile file(m_path);
    if (file.open(QIODevice::ReadOnly)) {
      const auto parts = QString::fromLatin1(file.readAll()).split(QLatin1Char(' '), Qt::SkipEmptyParts);
      if (!parts.isEmpty() && (parts[0] == QLatin1String("auto") || parts[0] == QLatin1String("opengl") ||
                               parts[0] == QLatin1String("software")))
        backend = parts[0];
      pending = parts.value(1) == QLatin1String("1");
      dismissed = parts.value(2) == QLatin1String("1");
      reason = parts.value(3) == QLatin1String("-") ? QString() : parts.value(3);
      // O marcador antigo também era alterado por processos que só
      // ativavam a janela. Reavaliar uma vez ao migrar ou reiniciar.
      const bool legacy = parts.value(5) != QLatin1String("v2");
      if (legacy || qAbs(parts.value(4).toLongLong() - bootId()) > 2) {
        if (pending || backend != QLatin1String("auto"))
          m_decision = QStringLiteral("Marcador antigo ou novo boot. Testando o renderizador padrão.");
        backend = QStringLiteral("auto");
        pending = dismissed = false;
        reason.clear();
      }
    }
    if (pending && backend != QLatin1String("software")) {
      const QString previous = backend;
      backend = backend == QLatin1String("auto") ? QStringLiteral("opengl") : QStringLiteral("software");
      reason = QStringLiteral("startup-interrupted");
      dismissed = false;
      m_decision = QStringLiteral("Abertura com %1 não confirmada. Usando %2.")
                       .arg(apiName(previous), apiName(backend));
    }
    if (backend == QLatin1String("auto"))
      reason.clear();
    m_backend = backend;
    m_reason = reason;
    m_dismissed = dismissed;
    if (backend == QLatin1String("opengl"))
      qputenv("QSG_RHI_BACKEND", "opengl");
    else if (backend == QLatin1String("software"))
      qputenv("QT_QUICK_BACKEND", "software");
  }

  // Não chamar em instâncias secundárias, testes ou sessões isoladas.
  void beginWindow() {
    if (m_path.isEmpty() || m_armed) return;
    if (!m_decision.isEmpty()) log(m_decision);
    m_armed = true;
    write(true);
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this,
            &GraphicsSafety::confirm);
  }

  ~GraphicsSafety() override { confirm(); }

  QString backend() const { return m_backend; }
  QString reason() const { return m_reason; }
  bool fallback() const { return m_backend != QLatin1String("auto") && !m_reason.isEmpty() && m_reason != QLatin1String("external"); }
  QString adapter() const { return m_adapter; }
  QString activeApi() const { return m_activeApi; }
  bool noticePending() const { return fallback() && !m_dismissed; }
  QString logPath() const { return m_logPath; }
  QString title() const {
    if (!fallback())
      return {};
    return tr("Modo de compatibilidade gráfica");
  }
  QString message() const {
    if (!fallback()) return {};
    return tr("A abertura anterior não foi confirmada. O Tonal está usando %1 por precaução. "
              "Você pode tentar o DirectX na próxima abertura.")
        .arg(m_backend == QLatin1String("software") ? tr("renderização por software") : tr("OpenGL"));
  }

  // Depois de carregar o QML: confirma o renderizador quando a janela já desenhou.
  void watch(QQmlApplicationEngine &engine) {
    for (QObject *root : engine.rootObjects()) {
      if (auto *window = qobject_cast<QQuickWindow *>(root)) {
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = QObject::connect(window, &QQuickWindow::frameSwapped, this, [this, window, connection] {
          QObject::disconnect(*connection);
          if (auto *renderer = window->rendererInterface())
            m_activeApi = apiLabel(renderer->graphicsApi());
          confirm();
          emit activeApiChanged();
        });
        return;
      }
    }
  }

  Q_INVOKABLE void dismissNotice() {
    m_dismissed = true;
    if (m_armed) write(false);
    emit noticeChanged();
  }
  // Volta ao Direct3D na próxima abertura (se cair de novo, o OpenGL volta sozinho).
  Q_INVOKABLE void retryDirectX() {
    if (!m_armed) return;
    log(QStringLiteral("Usuário pediu para tentar o DirectX de novo na próxima abertura."));
    m_retry = true;
    write(false);
  }

signals:
  void activeApiChanged();
  void noticeChanged();

private:
  static QString apiName(const QString &backend) {
    return backend == QLatin1String("opengl") ? QStringLiteral("OpenGL")
           : backend == QLatin1String("software") ? QStringLiteral("software")
                                                  : QStringLiteral("Direct3D");
  }
  static QString apiLabel(QSGRendererInterface::GraphicsApi api) {
    switch (api) {
    case QSGRendererInterface::Direct3D11: return QStringLiteral("Direct3D 11");
    case QSGRendererInterface::Direct3D12: return QStringLiteral("Direct3D 12");
    case QSGRendererInterface::OpenGL: return QStringLiteral("OpenGL");
    case QSGRendererInterface::Software: return QStringLiteral("Software (processador)");
    case QSGRendererInterface::Vulkan: return QStringLiteral("Vulkan");
    default: return QStringLiteral("Outro");
    }
  }
  static QString detectAdapter() {
#ifdef _WIN32
    DISPLAY_DEVICEW device{};
    device.cb = sizeof(device);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); ++i)
      if (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
        return QString::fromWCharArray(device.DeviceString);
#endif
    return {};
  }
  // Identifica o boot atual (minuto em que o Windows iniciou).
  static qint64 bootId() {
#ifdef _WIN32
    return (QDateTime::currentMSecsSinceEpoch() - qint64(GetTickCount64())) / 60000;
#else
    return 0;
#endif
  }
  void confirm() {
    if (!m_armed || m_confirmed) return;
    m_confirmed = true;
    write(false);
  }
  void write(bool pending) const {
    QSaveFile file(m_path);
    if (file.open(QIODevice::WriteOnly)) {
      const auto record = m_retry ? QByteArray("auto 0 0 - 0 v2") : QStringLiteral("%1 %2 %3 %4 %5 v2")
                     .arg(m_backend, pending ? QStringLiteral("1") : QStringLiteral("0"),
                          m_dismissed ? QStringLiteral("1") : QStringLiteral("0"),
                          m_reason.isEmpty() ? QStringLiteral("-") : m_reason, QString::number(bootId()))
                     .toLatin1();
      if (file.write(record) == record.size()) file.commit();
    }
  }
  void log(const QString &line) const {
    if (m_logPath.isEmpty())
      return;
    QFile file(m_logPath);
    if (file.size() > 64 * 1024)
      file.remove();
    if (file.open(QIODevice::Append | QIODevice::Text))
      file.write((QDateTime::currentDateTime().toString(Qt::ISODate) + QLatin1Char(' ') + m_adapter +
                  QStringLiteral(" | ") + line + QLatin1Char('\n'))
                     .toUtf8());
  }

  QString m_program, m_path, m_logPath, m_adapter, m_activeApi;
  QString m_backend = QStringLiteral("auto"), m_reason;
  QString m_decision;
  bool m_dismissed = false, m_armed = false, m_confirmed = false, m_retry = false;
};

} // namespace tonal
