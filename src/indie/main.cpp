#include <memory>
#include "CatalogService.h"
#include "DesktopUpdate.h"
#include "HubController.h"
#include "ThemeCatalog.h"
#include "ThemeIcon.h"
#include "audio/AudioEngine.hpp"
#include "companion/MusicCompanion.h"
#include "playback/PlaybackMemoryStore.h"
#include "sync/DriveSync.h"
#include "visual/LivingSceneController.h"
#include "visual/LivingSceneItem.h"
#include "visual/ViradaItem.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>
#include "../GraphicsSafety.h"
#include "../diagnostics/DevLogController.h"
#include "../WindowFrame.h"
extern "C" {
#include <libavutil/log.h>
}
int main(int argc, char **argv) {
  tonal::GraphicsSafety graphics("IndieTonal");
  QGuiApplication app(argc, argv);
  QGuiApplication::setFont(QFont(QStringLiteral("Segoe UI"), 10));
  QCoreApplication::setOrganizationName("Tonal");
#ifdef TONAL_HUB_SHELL
  const bool hubMode = true;
#else
  const bool hubMode = false;
#endif
  QCoreApplication::setApplicationName(hubMode ? "TonalHub" : "IndieTonal");
  QCoreApplication::setApplicationVersion(PROJECT_VERSION_STRING);
  QQuickStyle::setStyle("Basic");
  const auto args = app.arguments();
  int index = args.indexOf("--query");
  QString query = index >= 0 ? args.value(index + 1).left(160) : QString();
  const bool smoke = args.contains("--smoke-test");
  if (smoke)
    QCoreApplication::setOrganizationName("TonalSmokeTests");
  auto userHash = QCryptographicHash::hash(QDir::homePath().toUtf8(),
                                           QCryptographicHash::Sha256)
                      .toHex()
                      .left(16);
  QString name =
      app.applicationName() + "-" + userHash + (smoke ? "-smoke" : "");
  QLocalSocket client;
  client.connectToServer(name);
  if (client.waitForConnected(150)) {
    client.write(QJsonDocument(QJsonObject{{"query", query}})
                     .toJson(QJsonDocument::Compact));
    client.waitForBytesWritten(500);
    return 0;
  }
  QLocalServer server;
  server.setSocketOptions(QLocalServer::UserAccessOption);
  QLocalServer::removeServer(name);
  if (!server.listen(name))
    return 3;
  // Log de sistema (Configurações → Logs dev): antes dos serviços e destruído por último.
  std::unique_ptr<DevLogController> devLog;
  if (!hubMode)
    devLog = std::make_unique<DevLogController>(
        QStringLiteral("IndieTonal " PROJECT_VERSION_STRING),
        (smoke ? QDir::tempPath() + "/TonalIndieSmoke"
               : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)) +
            QStringLiteral("/logs-dev"));
  CatalogService catalog(nullptr, !smoke);
  HubController hub;
  MusicCompanion music(nullptr,smoke ? QDir::tempPath()+"/TonalIndieCompanionSmoke" : QString());
  // Backup no Google Drive só no IndieTonal de verdade: nem no modo Hub nem no teste rápido.
  std::unique_ptr<DriveSync> drive;
  if (!smoke && !hubMode) {
    drive = std::make_unique<DriveSync>(&music);
    music.setDriveSync(drive.get());
  }
  std::unique_ptr<tonal::audio::AudioEngine> audio;
  if (!hubMode)
    audio = std::make_unique<tonal::audio::AudioEngine>(
        nullptr, smoke ? QDir::tempPath() + "/TonalIndieSmoke" : QString());
  PlaybackMemoryStore playbackMemory(
      smoke || hubMode
          ? QString()
          : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                QStringLiteral("/playback-memory.json"));
  // URL query parameters can hold library tokens. Diagnostics use safe
  // messages.
  av_log_set_level(AV_LOG_QUIET);
  if (audio)
    QObject::connect(&catalog, &CatalogService::playable, audio.get(),
                     [audioPtr = audio.get(), &playbackMemory](const QUrl &url, const QString &title) {
                       audioPtr->openStreamAt(url, title, playbackMemory.takeResumePosition());
                     });
  ThemeCatalog theme;
  if (smoke) {
    const int themeArg = args.indexOf("--theme");
    if (themeArg >= 0) theme.setThemeId(args.value(themeArg + 1));
    const int fixtureArt = args.indexOf("--fixture-art");
    if (fixtureArt >= 0) {
      music.selectTrack({{"provider", "Fixture"}, {"id", "halloween-ui"},
                         {"uri", "fixture:halloween-ui"},
                         {"title", QString::fromUtf8("Música de teste · dados sintéticos")},
                         {"artist", "Artista de teste"}, {"album", "Album de demonstracao"},
                         {"durationMs", 180000},
                         {"image", QUrl::fromLocalFile(args.value(fixtureArt + 1)).toString()}});
      music.importLyrics(QString::fromUtf8("A noite abre outro caminho.\nAmanhã traz novas cores.\nVersos originais para este teste."));
      music.setBackground("Halloween");
    }
  }
  // Ícone da janela e dos atalhos do IndieTonal com o tema dele (src/ThemeIcon).
  auto themeIcon = [&theme, smoke] {
    QGuiApplication::setWindowIcon(tonal::themeicon::icon(theme.current()));
    if (!smoke)
      tonal::themeicon::applyToShortcuts(theme.current(), {QCoreApplication::applicationFilePath()}, false);
  };
  themeIcon();
  QObject::connect(&theme, &ThemeCatalog::changed, &app, themeIcon);
  DesktopUpdate desktopUpdate;
  LivingSceneController livingScene;
  qmlRegisterType<ViradaItem>("TonalLiving", 1, 0, "ViradaCanvas");
  qmlRegisterType<LivingSceneItem>("TonalLiving", 1, 0, "LivingSceneCanvas");
  if (audio) {
    audio->setVisualTap([](void *ctx, const float *pcm, size_t count) noexcept {
      static_cast<LivingSceneController *>(ctx)->pushAudioSamples(pcm, count);
    }, &livingScene);
  }
  QQmlApplicationEngine engine;
  engine.rootContext()->setContextProperty("livingScene", &livingScene);
  engine.rootContext()->setContextProperty("desktopUpdate", &desktopUpdate);
  if (!smoke)
    QTimer::singleShot(1800, &desktopUpdate, [&desktopUpdate]{ desktopUpdate.check(true); });
  engine.rootContext()->setContextProperty("indieTheme", &theme);
  engine.rootContext()->setContextProperty("catalog", &catalog);
  engine.rootContext()->setContextProperty("hub", &hub);
  engine.rootContext()->setContextProperty("music", &music);
  engine.rootContext()->setContextProperty("playbackMemory", &playbackMemory);
  QTimer historyTimer;historyTimer.setInterval(1000);
  QObject::connect(&historyTimer,&QTimer::timeout,&app,[&] {if(audio){music.stories()->setPlaying(audio->localPlaying());music.pulse(audio->localPlaying(),audio->positionMs());}});historyTimer.start();
  // Estado de reprodução para o diretor visual (Papai Noel, luzes e partículas).
  {
    auto epoch = std::make_shared<quint64>(1);
    auto lastKey = std::make_shared<QString>();
    auto livingPoll = new QTimer(&app);
    livingPoll->setInterval(250);
    QObject::connect(livingPoll, &QTimer::timeout, &app, [&, epoch, lastKey] {
      const auto cur = music.current();
      const QString key = cur.value(QStringLiteral("uri")).toString() + QLatin1Char('|') + cur.value(QStringLiteral("title")).toString();
      if (key != *lastKey) {
        const bool had = !lastKey->isEmpty();
        *lastKey = key;
        ++*epoch;
        if (had) livingScene.onTrackChange(*epoch, true);
      }
      const bool playing = audio && audio->localPlaying();
      livingScene.onPlaybackState(*epoch, playing, false, key.size() <= 1);
    });
    livingPoll->start();
  }
  if(audio)QObject::connect(&music,&MusicCompanion::seekRequested,audio.get(),&tonal::audio::AudioEngine::seekLocal);
  engine.rootContext()->setContextProperty("audio", audio.get());
  engine.rootContext()->setContextProperty("graphicsSafety", &graphics);
  engine.rootContext()->setContextProperty("devLog", devLog.get());
  if (devLog) {
    using tonal::diagnostics::Level;
    const auto note = [](Level level, const char *area, const QString &text) {
      if (!text.isEmpty())
        tonal::diagnostics::note(level, area, text.toUtf8().constData());
    };
    const auto guess = [note](const char *area, const QString &text) {
      note(tonal::diagnostics::guessLevel(text.toUtf8().constData()), area, text);
    };
    QObject::connect(&music, &MusicCompanion::message, &app, [guess](const QString &text) { guess("aviso na tela", text); });
    QObject::connect(&catalog, &CatalogService::changed, &app, [&catalog, guess, last = QStringList()]() mutable {
      const auto now = catalog.messages();
      for (const auto &text : now)
        if (!last.contains(text)) guess("catálogo", text);
      last = now;
    });
    QObject::connect(&graphics, &tonal::GraphicsSafety::activeApiChanged, &app, [&graphics, note] {
      note(graphics.fallback() ? Level::Warn : Level::Ok, "vídeo", "Janela desenhada com " + graphics.activeApi());
    });
    if (audio) {
      auto *engineAudio = audio.get();
      QObject::connect(engineAudio, &tonal::audio::AudioEngine::backendFailed, &app,
                       [note](const QString &text) { note(Level::Error, "áudio", text); });
      QObject::connect(engineAudio, &tonal::audio::AudioEngine::diagnosticsChanged, &app,
                       [engineAudio, guess, last = QString()]() mutable {
        const QString text = engineAudio->diagnostics().section(QStringLiteral(" · FFmpeg"), 0, 0).section(QStringLiteral(" · fila"), 0, 0);
        if (text != last) guess("áudio", text);
        last = text;
      });
      QObject::connect(engineAudio, &tonal::audio::AudioEngine::localChanged, &app,
                       [engineAudio, note, last = QString()]() mutable {
        const QString state = engineAudio->sourceFailed() ? QStringLiteral("Fonte falhou")
                              : !engineAudio->localActive() ? QStringLiteral("Parado")
                              : engineAudio->localPlaying() ? QStringLiteral("Reproduzindo") : QStringLiteral("Pausado");
        if (state != last)
          note(engineAudio->sourceFailed() ? Level::Error : Level::Info, "reprodução", state);
        last = state;
      });
      devLog->setHealthSource([engineAudio] {
        return std::pair<bool, qint64>(engineAudio->localPlaying(), engineAudio->metrics().value("underruns").toLongLong());
      });
    }
  }
  engine.rootContext()->setContextProperty("hubMode", hubMode);
  engine.rootContext()->setContextProperty("initialQuery", query);
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
  if (!smoke) graphics.beginWindow();
  engine.load(
      QUrl(hubMode ? "qrc:/indie/HubMain.qml" : "qrc:/indie/IndieMain.qml"));
  tonal::WindowFrame::install(qobject_cast<QWindow *>(engine.rootObjects().value(0)));
  graphics.watch(engine);
  int localFileArg = args.indexOf("--local-file");
  if (audio && localFileArg >= 0)
    QTimer::singleShot(0, &app, [&] {
      audio->openFile(QUrl::fromLocalFile(args.value(localFileArg + 1)));
    });
  int panelArg = args.indexOf("--panel");
  if (smoke && panelArg >= 0)
    QTimer::singleShot(50, &app, [&] {
      if (auto *root = engine.rootObjects().value(0))
        QMetaObject::invokeMethod(
            root, "showPanel",
            Q_ARG(QVariant, QVariant(args.value(panelArg + 1))));
    });
  QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
    while (auto *socket = server.nextPendingConnection()) {
      auto buffer = std::make_shared<QByteArray>();
      auto handle = [&, socket, buffer] {
        if (socket->property("handled").toBool())
          return;
        buffer->append(socket->readAll());
        if (buffer->size() > 4096) {
          socket->abort();
          return;
        }
        auto doc = QJsonDocument::fromJson(*buffer);
        if (!doc.isObject())
          return;
        socket->setProperty("handled", true);
        if (doc.object()["action"] == "pause") {
          if (audio && audio->localPlaying())
            audio->toggleLocalPlay();
          socket->disconnectFromServer();
          return;
        }
        QString q = doc.object()["query"].toString().left(160);
        if (!hubMode && !q.isEmpty())
          catalog.search(q);
        if (auto *window =
                qobject_cast<QWindow *>(engine.rootObjects().value(0))) {
          tonal::WindowFrame::bringToFront(window);
        }
        socket->disconnectFromServer();
      };
      QObject::connect(socket, &QLocalSocket::readyRead, &app, handle);
      if (socket->bytesAvailable())
        QTimer::singleShot(0, socket, handle);
      QObject::connect(socket, &QLocalSocket::disconnected, socket,
                       &QObject::deleteLater);
      QTimer::singleShot(2000, socket, [socket] {
        socket->abort();
        socket->deleteLater();
      });
    }
  });
  int holdArg = args.indexOf("--hold-ms");
  // Captura intermediária (testes visuais): compara dois instantes da mesma execução.
  int earlyShot = args.indexOf("--screenshot-early");
  if (smoke && earlyShot >= 0)
    QTimer::singleShot(qMax(300, (holdArg >= 0 ? qBound(900, args.value(holdArg + 1).toInt(), 20000) : 900) - 1500),
                       &app, [&] {
                         if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
                           window->grabWindow().save(args.value(earlyShot + 1));
                       });
  if (smoke)
    QTimer::singleShot(
        holdArg >= 0 ? qBound(900, args.value(holdArg + 1).toInt(), 20000)
                     : (query.isEmpty() ? 900 : 12000),
        &app, [&] {
          int screenshot = args.indexOf("--screenshot");
          if (screenshot >= 0)
            if (auto *window =
                    qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
              window->grabWindow().save(args.value(screenshot + 1));
          int stateArg = args.indexOf("--state-file");
          if (stateArg >= 0) {
            QFile file(args.value(stateArg + 1));
            if (file.open(QIODevice::WriteOnly))
              file.write(
                  QJsonDocument(
                      QJsonObject{
                          {"query", catalog.query()},
                          {"items",
                           QJsonArray::fromVariantList(catalog.items())},
                          {"liveStatus", catalog.liveStatus()},
                          {"messages",
                           QJsonArray::fromStringList(catalog.messages())},
                          {"busy", catalog.busy()},
                          {"playing", audio && audio->localPlaying()},
                          {"positionMs", audio ? audio->positionMs() : 0},
                          {"durationMs", audio ? audio->durationMs() : 0}})
                      .toJson());
          }
          app.exit(engine.rootObjects().size() == 1 ? 0 : 4);
        });
  const int code = app.exec();
  if (audio)
    audio->setVisualTap(nullptr, nullptr);
  return code;
}
