#include "DevLogEvents.h"

#include "App.h"
#include "DevLogController.h"
#include "GraphicsSafety.h"
#include "sync/DriveSync.h"

namespace tonal {
using diagnostics::Level;
namespace {
void note(Level level, const char *area, const QString &text) {
    if (!text.isEmpty())
        diagnostics::note(level, area, text.toUtf8().constData());
}
void guess(const char *area, const QString &text) {
    note(diagnostics::guessLevel(text.toUtf8().constData()), area, text);
}
}

void connectDevLog(App &app, DevLogController &log) {
    auto *player = app.player();
    auto *engine = app.librespot();
    auto *auth = app.auth();
    auto *api = app.api();
    auto *audio = app.audio();

    QObject::connect(player, &Player::message, &log, [](const QString &text) { guess("aviso na tela", text); });
    QObject::connect(app.music(), &MusicCompanion::message, &log, [](const QString &text) { guess("aviso na tela", text); });
    QObject::connect(auth, &AuthManager::authenticatedChanged, &log, [auth] {
        note(Level::Info, "conta", auth->isAuthenticated() ? QStringLiteral("Sessão do Spotify ativa") : QStringLiteral("Sem sessão do Spotify"));
    });
    QObject::connect(auth, &AuthManager::lastErrorChanged, &log, [auth] { note(Level::Error, "conta", auth->lastError()); });
    QObject::connect(api, &SpotifyApi::rateLimitedChanged, &log, [api] {
        note(api->isRateLimited() ? Level::Warn : Level::Ok, "Spotify",
             api->isRateLimited() ? QStringLiteral("O Spotify limitou as consultas; o app aguarda o prazo informado")
                                  : QStringLiteral("Limite de consultas encerrado"));
    });
    QObject::connect(engine, &LibrespotProcess::stateChanged, &log, [engine, last = -1]() mutable {
        const int state = engine->state();
        if (state == last)
            return;
        last = state;
        const auto level = state == LibrespotProcess::Ready ? Level::Ok
                           : state == LibrespotProcess::Crashed || state == LibrespotProcess::NotFound ? Level::Error : Level::Info;
        note(level, "motor Spotify", engine->statusText());
    });
    auto playback = [player, last = QString()]() mutable {
        if (!player->hasTrack())
            return;
        const QString key = player->trackUri() + (player->isPlaying() ? QLatin1Char('1') : QLatin1Char('0'));
        if (key == last)
            return;
        last = key;
        // Sem nome de música: o endereço já identifica a faixa para a análise.
        note(Level::Info, "reprodução",
             QStringLiteral("%1 %2 (posição %3 s, %4 na fila)")
                 .arg(player->isPlaying() ? QStringLiteral("Tocando") : QStringLiteral("Pausado"),
                      player->trackUri().isEmpty() ? QStringLiteral("arquivo local") : player->trackUri())
                 .arg(player->displayPositionMs() / 1000)
                 .arg(player->queue().size()));
    };
    QObject::connect(player, &Player::stateChanged, &log, playback);

    QObject::connect(audio, &audio::AudioEngine::backendFailed, &log, [](const QString &text) { note(Level::Error, "áudio", text); });
    QObject::connect(audio, &audio::AudioEngine::spotifyInputInvalid, &log, [](const QString &text) { note(Level::Error, "áudio", "Áudio inválido recebido: " + text); });
    QObject::connect(audio, &audio::AudioEngine::diagnosticsChanged, &log, [audio, last = QString()]() mutable {
        const QString text = audio->diagnostics().section(QStringLiteral(" · FFmpeg"), 0, 0).section(QStringLiteral(" · fila"), 0, 0);   // sem os contadores, que mudam sempre
        if (text != last)
            guess("áudio", text);
        last = text;
    });
    if (auto *drive = qobject_cast<DriveSync *>(app.music()->driveSync()))
        QObject::connect(drive, &DriveSync::changed, &log, [drive, last = QString()]() mutable {
            if (drive->status() != last)
                guess("backup", drive->status());
            last = drive->status();
        });
    log.setHealthSource([player, audio] {
        return std::pair<bool, qint64>(player->isPlaying() && (player->playingHere() || player->localPlayback()),
                                       audio->metrics().value(QStringLiteral("underruns")).toLongLong());
    });
}

void connectGraphicsLog(GraphicsSafety &graphics) {
    QObject::connect(&graphics, &GraphicsSafety::activeApiChanged, &graphics, [&graphics] {
        note(graphics.fallback() ? Level::Warn : Level::Ok, "vídeo",
             QStringLiteral("Janela desenhada com %1 (%2)").arg(graphics.activeApi(), graphics.adapter()));
    });
}
}
