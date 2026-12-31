#include <QFont>
#include <memory>
#include <QFontInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTranslator>
#include <QWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <QDebug>
#include <QLocalServer>
#include <QLocalSocket>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QJsonDocument>

#include "App.h"
#include "GraphicsSafety.h"
#include "diagnostics/DevLogController.h"
#include "diagnostics/DevLogEvents.h"
#include "WindowFrame.h"
#include "DesktopUpdate.h"
#include "MediaControls.h"
#include "NetworkFactory.h"
#include "visual/LivingSceneController.h"
#include "visual/LivingSceneItem.h"
#include "visual/ViradaItem.h"
#include "Player.h"
#ifdef TONAL_ADVANCED_AUDIO
#include "audio/AudioEngine.hpp"
#endif

int main(int argc, char *argv[])
{
    MediaControls::setAppUserModelId();
    tonal::GraphicsSafety graphics("Tonalify");

    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Tonal"));
    QGuiApplication::setApplicationName(QStringLiteral("Tonal"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Tonalify"));
    QGuiApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    const bool audioSmokeTest=app.arguments().contains(QStringLiteral("--audio-smoke-test"));
    QLocalServer instance;
    const bool isolated=audioSmokeTest||app.arguments().contains(QStringLiteral("--local-only"));
    if(!isolated){
        QString name="Tonalify-"+QCryptographicHash::hash(QDir::homePath().toUtf8(),QCryptographicHash::Sha256).toHex().left(16);
        QLocalSocket existing;existing.connectToServer(name);
        if(existing.waitForConnected(150)){existing.write("{\"action\":\"activate\"}");existing.waitForBytesWritten(500);return 0;}
        instance.setSocketOptions(QLocalServer::UserAccessOption);QLocalServer::removeServer(name);
        if(!instance.listen(name))return 3;
    }
    if(audioSmokeTest){QCoreApplication::setOrganizationName(QStringLiteral("TonalSmokeTests"));QCoreApplication::setApplicationName(QStringLiteral("AudioUi"));}

    // Os textos do código são em português; o inglês vem de i18n/tonal_en.ts, compilado para dentro do .exe.
    // O idioma vale do início ao fim da execução: trocar pede para reiniciar (App::setLanguage).
    const QString language = App::startupLanguage();
    QTranslator translator;
    if (language == QLatin1String("en") && translator.load(QStringLiteral(":/i18n/tonal_en.qm")))
        QCoreApplication::installTranslator(&translator);
    // Datas e números do QML (Qt.locale()) no mesmo idioma.
    QLocale::setDefault(language == QLatin1String("en") ? QLocale(QLocale::English, QLocale::UnitedStates)
                                                        : QLocale(QLocale::Portuguese, QLocale::Brazil));

    // "Basic" é o estilo mais leve do Qt Quick Controls; o visual é todo nosso.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

#ifdef Q_OS_WIN
    QFont font(QStringLiteral("Segoe UI Variable Text"));
    if (!QFontInfo(font).exactMatch())
        font = QFont(QStringLiteral("Segoe UI"));
#else
    QFont font;
#endif
    font.setPointSizeF(10);
    font.setHintingPreference(QFont::PreferNoHinting);
    QGuiApplication::setFont(font);

    int code = 0;
    {
        // Antes de tudo e destruído por último: cobre a abertura e o encerramento.
        std::unique_ptr<DevLogController> devLog;
        devLog = std::make_unique<DevLogController>(QStringLiteral("Tonalify " PROJECT_VERSION_STRING),
            (isolated ? QDir::tempPath() + QStringLiteral("/TonalifyIsolated")
                      : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)) + QStringLiteral("/logs-dev"));
        NetworkFactory networkFactory;
        App backend(nullptr);
        tonal::connectDevLog(backend, *devLog);
        App::setInstance(&backend);

        DesktopUpdate desktopUpdate;
        LivingSceneController livingScene;
        qmlRegisterType<ViradaItem>("TonalLiving", 1, 0, "ViradaCanvas");
        qmlRegisterType<LivingSceneItem>("TonalLiving", 1, 0, "LivingSceneCanvas");
#ifdef TONAL_ADVANCED_AUDIO
        if (auto *ae = backend.audio()) {
            ae->setVisualTap([](void *ctx, const float *pcm, size_t count) noexcept {
                static_cast<LivingSceneController *>(ctx)->pushAudioSamples(pcm, count);
            }, &livingScene);
        }
#endif
        // Eventos reais de reprodução para o diretor visual (Papai Noel, luzes e
        // partículas). Sem isso o diretor ficava parado no estado inicial.
        {
            auto *player = backend.player();
            struct LivingTrackState { quint64 epoch = 1; QString uri; int lastPos = 0; int lastDur = 0; };
            auto st = std::make_shared<LivingTrackState>();
            st->uri = player->trackUri();
            auto pushState = [player, st, &livingScene] {
                livingScene.onPlaybackState(st->epoch, player->isPlaying(), false, !player->hasTrack());
            };
            QObject::connect(player, &Player::stateChanged, &livingScene, pushState);
            QObject::connect(player, &Player::positionChanged, &livingScene, [player, st] {
                st->lastPos = player->displayPositionMs();
                st->lastDur = player->durationMs();
            });
            QObject::connect(player, &Player::trackChanged, &livingScene, [player, st, pushState, &livingScene] {
                const QString uri = player->trackUri();
                if (uri == st->uri)
                    return;
                const bool hadTrack = !st->uri.isEmpty();
                st->uri = uri;
                ++st->epoch;
                // Pulo manual quando a faixa anterior ainda estava longe do fim.
                const bool manual = hadTrack && st->lastDur > 0 && st->lastPos < st->lastDur - 4000;
                if (hadTrack && !uri.isEmpty())
                    livingScene.onTrackChange(st->epoch, manual);
                st->lastPos = 0;
                pushState();
            });
            pushState();
#ifdef TONAL_ADVANCED_AUDIO
            if (auto *ae = backend.audio()) {
                auto *underrunPoll = new QTimer(&livingScene);
                underrunPoll->setInterval(2000);
                QObject::connect(underrunPoll, &QTimer::timeout, &livingScene, [ae, &livingScene] {
                    livingScene.reportUnderruns(ae->metrics().value(QStringLiteral("underruns")).toInt());
                });
                underrunPoll->start();
            }
#endif
        }
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("livingScene"), &livingScene);
        engine.rootContext()->setContextProperty(QStringLiteral("desktopUpdate"), &desktopUpdate);
        engine.rootContext()->setContextProperty(QStringLiteral("graphicsSafety"), &graphics);
        engine.rootContext()->setContextProperty(QStringLiteral("devLog"), devLog.get());
        tonal::connectGraphicsLog(graphics);
        engine.setNetworkAccessManagerFactory(&networkFactory);
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                         &app, [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
        if (!isolated) graphics.beginWindow();
        engine.loadFromModule("Tonal", "Main");
        tonal::WindowFrame::install(qobject_cast<QWindow *>(engine.rootObjects().value(0)));
        graphics.watch(engine);
        if (!isolated)
            QTimer::singleShot(1800, &desktopUpdate, [&desktopUpdate]{ desktopUpdate.check(true); });
        QObject::connect(&instance,&QLocalServer::newConnection,&app,[&]{
            while(auto *socket=instance.nextPendingConnection()){
                auto buffer=std::make_shared<QByteArray>();
                auto handle=[&,socket,buffer]{
                    if(socket->property("handled").toBool())return;
                    buffer->append(socket->readAll());if(buffer->size()>4096){socket->abort();return;}
                    auto doc=QJsonDocument::fromJson(*buffer);if(!doc.isObject())return;
                    socket->setProperty("handled",true);
                    if(doc.object()["action"]=="pause"){backend.player()->pause();}
                    else if(auto *window=qobject_cast<QWindow*>(engine.rootObjects().value(0))){tonal::WindowFrame::bringToFront(window);}
                    socket->disconnectFromServer();
                };
                QObject::connect(socket,&QLocalSocket::readyRead,&app,handle);
                if(socket->bytesAvailable())QTimer::singleShot(0,socket,handle);
                QObject::connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
                QTimer::singleShot(2000,socket,[socket]{socket->abort();socket->deleteLater();});
            }
        });

        // Teclas de mídia e painel de mídia do Windows: precisam da janela principal.
        MediaControls media(backend.player());
        if (!audioSmokeTest) {
            if (auto *window = qobject_cast<QWindow *>(engine.rootObjects().value(0)))
                media.attach(window);
        }
        const int fileArgument=app.arguments().indexOf(QStringLiteral("--local-file"));
        if(fileArgument>=0&&fileArgument+1<app.arguments().size()){
            const auto url=QUrl::fromLocalFile(app.arguments().at(fileArgument+1));
            QTimer::singleShot(0,&backend,[&backend,url]{backend.audio()->openFile(url);});
        }
        if(audioSmokeTest){
            backend.audio()->reset();
            // Wait for asynchronous device discovery instead of assuming that
            // HRTF is available 600 ms after startup on a busy test machine.
            auto *poll=new QTimer(&app);poll->setInterval(100);
            auto elapsed=std::make_shared<QElapsedTimer>();elapsed->start();
            QObject::connect(poll,&QTimer::timeout,&app,[&,poll,elapsed,clicked=false]() mutable {
                auto *root=engine.rootObjects().value(0);auto *panel=root?root->property("audioEffectsController").value<QObject*>():nullptr;
                auto *button=root?root->findChild<QObject*>(QStringLiteral("hrtfMode")):nullptr;
                if(!clicked&&button&&button->property("enabled").toBool()){clicked=true;QMetaObject::invokeMethod(button,"clicked");return;}
                const int bands=panel?panel->property("instantiatedBandCount").toInt():0;
                const bool hrtf=button&&button->property("enabled").toBool()&&button->property("checked").toBool()&&backend.audio()->hrtfActive();
                const bool ok=panel&&panel->property("opened").toBool()&&bands==10&&backend.audio()->positionMs()>100&&hrtf;
                if(ok||elapsed->elapsed()>9000){poll->stop();qInfo()<<"AUDIO_UI_SMOKE"<<ok<<"EQ bands"<<bands<<"position"<<backend.audio()->positionMs()<<"stereo HRTF selection"<<hrtf;app.exit(ok?0:2);}
            });poll->start();
        }

        code = app.exec();
#ifdef TONAL_ADVANCED_AUDIO
        if (auto *ae = backend.audio())
            ae->setVisualTap(nullptr, nullptr);
#endif
    } // o App sai daqui: o librespot já parou quando a instância nova abrir

    if (App::restartRequested())
        QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments().mid(1));
    return code;
}
