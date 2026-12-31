#include "Player.h"
#include "diagnostics/DevNote.hpp"
#include "playback/ListeningMix.hpp"
#include "playback/TransitionMixer.hpp"
#include "playback/QueueLimit.hpp"
#include <QRandomGenerator>

#include "AuthManager.h"
#include "LibrespotProcess.h"
#include "SpotifyApi.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <climits>
#include <algorithm>
#include <utility>

namespace {

// Escolhe a menor imagem com largura >= minWidth (as imagens vêm da maior para
// a menor).
QString pickImage(const QJsonArray &images, int minWidth) {
  QString best;
  int bestWidth = INT_MAX;
  for (const QJsonValue &v : images) {
    const QJsonObject img = v.toObject();
    const int w = img.value(QStringLiteral("width")).toInt(0);
    const QString url = img.value(QStringLiteral("url")).toString();
    if (w == 0 && best.isEmpty())
      best = url; // imagens de playlist às vezes vêm sem tamanho
    if (w >= minWidth && w < bestWidth) {
      best = url;
      bestWidth = w;
    }
  }
  if (best.isEmpty() && !images.isEmpty())
    best = images.first().toObject().value(QStringLiteral("url")).toString();
  return best;
}

QString joinArtists(const QJsonArray &artists) {
  QStringList names;
  for (const QJsonValue &a : artists)
    names << a.toObject().value(QStringLiteral("name")).toString();
  return names.join(QStringLiteral(", "));
}

QVariantMap simplifyItem(const QJsonObject &item) {
  QVariantMap m;
  m.insert(QStringLiteral("name"),
           item.value(QStringLiteral("name")).toString());
  m.insert(QStringLiteral("uri"), item.value(QStringLiteral("uri")).toString());
  m.insert(QStringLiteral("durationMs"),
           item.value(QStringLiteral("duration_ms")).toInt());
  if (item.contains(QStringLiteral("album"))) {
    const QJsonObject album = item.value(QStringLiteral("album")).toObject();
    const auto artists = item.value(QStringLiteral("artists")).toArray();
    m.insert(QStringLiteral("artistCredits"), artists.toVariantList());
    m.insert(QStringLiteral("artistId"), artists.isEmpty() ? QString() : artists.first().toObject().value(QStringLiteral("id")).toString());
    m.insert(QStringLiteral("albumId"), album.value(QStringLiteral("id")).toString());
    m.insert(QStringLiteral("album"), album.value(QStringLiteral("name")).toString());
    m.insert(QStringLiteral("year"), album.value(QStringLiteral("release_date")).toString().left(4).toInt());
    m.insert(QStringLiteral("artists"),
             joinArtists(item.value(QStringLiteral("artists")).toArray()));
    m.insert(QStringLiteral("coverUrl"),
             pickImage(album.value(QStringLiteral("images")).toArray(), 64));
  } else { // episódio de podcast
    const QJsonObject show = item.value(QStringLiteral("show")).toObject();
    m.insert(QStringLiteral("artists"),
             show.value(QStringLiteral("name")).toString());
    m.insert(QStringLiteral("coverUrl"),
             pickImage(item.value(QStringLiteral("images")).toArray(), 64));
  }
  return m;
}

} // namespace

Player::Player(SpotifyApi *api, LibrespotProcess *librespot, AuthManager *auth,
               QObject *parent)
    : QObject(parent), m_api(api), m_librespot(librespot), m_auth(auth) {
  m_volume = qBound(0, QSettings().value(QStringLiteral("player/volume"), 60).toInt(), 100);
  {
    QSettings settings;
    m_transitionsEnabled = settings.value(QStringLiteral("transitions/enabled"), false).toBool();
    m_trimSilenceEnabled = settings.value(QStringLiteral("transitions/trimSilence"), false).toBool();
    const auto effect = settings.value(QStringLiteral("transitions/effect"), QStringLiteral("random")).toString();
    if (effect == QLatin1String("random") ||
        tonal::playback::transitionEffectFromId(effect.toStdString()) != tonal::playback::TransitionEffect::Count)
      m_transitionEffect = effect;
    m_transitionSeconds = tonal::playback::clampTransitionSeconds(
        settings.value(QStringLiteral("transitions/seconds"), 6).toInt());
    m_transitionIntroSeconds = tonal::playback::clampTransitionSeconds(
        settings.value(QStringLiteral("transitions/introSeconds"), 6).toInt());
    const auto curve = settings.value(QStringLiteral("transitions/curve"), QStringLiteral("equal-power")).toString();
    if (curve == QLatin1String("equal-power") || curve == QLatin1String("linear") || curve == QLatin1String("adaptive"))
      m_transitionCurve = curve;
    m_transitionIntensity = qBound(0.0, settings.value(QStringLiteral("transitions/intensity"), 1.0).toDouble(), 1.0);
  }

  m_pollTimer.setSingleShot(true);
  connect(&m_pollTimer, &QTimer::timeout, this, &Player::refresh);

  m_memorySaveTimer.setSingleShot(true);
  connect(&m_memorySaveTimer, &QTimer::timeout, this, &Player::savePlaybackMemoryNow);

  // Só redesenha a barra de progresso enquanto toca.
  m_tickTimer.setInterval(100);
  connect(&m_tickTimer, &QTimer::timeout, this, [this] {
    emit positionChanged();
    maybeArmTransition();
    if (m_isPlaying && !m_memory.filePath().isEmpty() &&
        (!m_memoryPeriodicClock.isValid() || m_memoryPeriodicClock.elapsed() >= 10000)) {
      m_memoryPeriodicClock.restart();
      scheduleMemorySave(0);
    }
    if (m_durationMs > 0 && positionMs() >= m_durationMs)
      refreshSoon(300);
  });

  // Throttle (not debounce): dragging continuously still updates the device.
  // One request in flight + one latest value; never a queue of mouse pixels.
  m_volumeTimer.setSingleShot(true);
  m_volumeTimer.setInterval(150);
  connect(&m_volumeTimer, &QTimer::timeout, this, [this] {
    QSettings().setValue(QStringLiteral("player/volume"), m_volume);
    dispatchVolume();
  });

  m_seekTimer.setSingleShot(true);
  m_seekTimer.setInterval(60);
  connect(&m_seekTimer, &QTimer::timeout, this, [this] {
    if (m_seekTarget < 0 || localPlayback())
      return;
    m_api->put(QStringLiteral("/me/player/seek"),
               {{QStringLiteral("position_ms"), m_seekTarget}}, {},
               [this](int, const QJsonDocument &) { refreshSoon(900); });
  });

  connect(m_librespot, &LibrespotProcess::playbackEvent, this,
          [this] { refreshSoon(250); });
  connect(m_librespot, &LibrespotProcess::queueEditFinished, this, &Player::finishQueueEdit);
  connect(m_api, &SpotifyApi::rateLimitedChanged, this, [this] {
    if (!m_api->isRateLimited() && !localPlayback() && m_auth->isAuthenticated())
      refreshSoon(1000);
  });
  connect(m_librespot, &LibrespotProcess::stateChanged, this, &Player::queueChanged);
  connect(m_librespot, &LibrespotProcess::sessionLost, this,
          &Player::rememberForResume);
  connect(m_librespot, &LibrespotProcess::stateChanged, this, [this] {
    if (m_librespot->state() == LibrespotProcess::Ready) {
      m_engineReadyClock.restart();
      if (m_deferredRestorePlay && m_restoredPending && m_librespot->queueResumeAvailable()) {
        resumeRestoredPlayback();
      }
      findLocalDevice(8);
    }
    else if (!m_localDeviceId.isEmpty() &&
             m_librespot->state() != LibrespotProcess::NeedsLogin) {
      if (m_activeDeviceId == m_localDeviceId) {
        m_activeDeviceId.clear();
        m_activeDeviceName.clear();
      }
      m_localDeviceId.clear();
      emit localDeviceChanged();
      emit stateChanged();
    }
  });
  connect(m_auth, &AuthManager::authenticatedChanged, this, [this] {
    m_queueCatalogUri.clear();
    m_queueCatalogRows.clear();
    m_queueCatalogAge.invalidate();
    if (m_auth->isAuthenticated()) {
      if (!hasTrack() && !m_restoredPending)
        loadPlaybackMemory();
      refresh();
      if (m_librespot->state() == LibrespotProcess::Ready)
        findLocalDevice(8);
    } else {
      clearPlaybackMemory();
      cancelResume();
      m_pollTimer.stop();
      clearState();
    }
  });

  if (m_auth->isAuthenticated())
    QTimer::singleShot(0, this, &Player::refresh);
}

Player::~Player() {
  m_memorySaveTimer.stop();
  savePlaybackMemoryNow();
}

void Player::setAudioEngine(tonal::audio::AudioEngine *engine) {
  m_audio = engine;
  if (m_audio) {
    m_audio->setTransitionCurve(int(tonal::playback::transitionCurveFromId(m_transitionCurve.toStdString())));
    m_audio->setTransitionIntensity(float(m_transitionIntensity));
  }
  connect(engine, &tonal::audio::AudioEngine::localChanged, this, [this] {
    if (localPlayback()) {
      clearRestoredPending();
      cancelResume();
      m_librespot->setPlaybackExpected(false);
      m_tickTimer.stop();
      cancelVolume();
      m_audio->setLocalVolume(m_volume);
      scheduleMemorySave(500);
    }
    emit trackChanged();
    emit stateChanged();
    emit positionChanged();
    emit likedChanged();
    if (!localPlayback())
      refreshSoon(300);
  });
  connect(engine, &tonal::audio::AudioEngine::positionChanged, this, [this] {
    emit positionChanged();
    if (localPlayback() && !m_memory.filePath().isEmpty() &&
        (!m_memoryPeriodicClock.isValid() || m_memoryPeriodicClock.elapsed() >= 10000)) {
      m_memoryPeriodicClock.restart();
      scheduleMemorySave(0);
    }
  });
  connect(engine, &tonal::audio::AudioEngine::backendFailed, this,
          &Player::message);
  connect(engine, &tonal::audio::AudioEngine::settingsChanged, this,
          &Player::transitionsChanged);
}

// ---------------------------------------------------------------- transições

QVariantList Player::transitionEffects() const {
  struct Entry { const char *id, *name, *description; };
  static const Entry entries[] = {
      {"random", QT_TR_NOOP("Aleatório"), QT_TR_NOOP("Um efeito diferente a cada troca de música.")},
      {"fade", QT_TR_NOOP("Fade cruzado"), QT_TR_NOOP("A música atual baixa enquanto a próxima sobe, sem buraco de volume.")},
      {"echo", QT_TR_NOOP("Eco de despedida"), QT_TR_NOOP("A música atual se repete em ecos de um lado para o outro enquanto a próxima entra.")},
      {"filter", QT_TR_NOOP("Troca de graves"), QT_TR_NOOP("O filtro fecha a música atual; a próxima entra sem graves até assumir a pista.")},
      {"brake", QT_TR_NOOP("Freio de vinil"), QT_TR_NOOP("A música atual desacelera como um toca-discos desligado e a próxima cai em seguida.")},
      {"reverb", QT_TR_NOOP("Banho de reverb"), QT_TR_NOOP("A música atual se dissolve num salão de reverb por baixo da próxima.")},
      {"roll", QT_TR_NOOP("Loop acelerado"), QT_TR_NOOP("Trechos cada vez menores da música atual se repetem até a próxima explodir.")},
      {"orbit", QT_TR_NOOP("Órbita estéreo"), QT_TR_NOOP("O fim da faixa passeia entre os fones enquanto a próxima entra com o estéreo original.")},
      {"reverse", QT_TR_NOOP("Fita ao contrário"), QT_TR_NOOP("O fim da faixa volta de trás pra frente por baixo da próxima.")},
      {"radio", QT_TR_NOOP("Rádio de bolso"), QT_TR_NOOP("A música vai ganhando o som estreito e levemente saturado de um rádio antigo.")},
      {"pulse", QT_TR_NOOP("Pulso crescente"), QT_TR_NOOP("O volume pulsa cada vez mais rápido, sem repetir nenhum trecho.")},
      {"flanger", QT_TR_NOOP("Jato de guitarra"), QT_TR_NOOP("Uma cópia com atraso variável cria um flanger que varre o final da faixa.")},
  };
  QVariantList result;
  for (const auto &entry : entries)
    result << QVariantMap{{"id", QString::fromLatin1(entry.id)},
                          {"name", tr(entry.name)},
                          {"description", tr(entry.description)}};
  return result;
}

bool Player::transitionsAvailable() const {
  return m_audio && m_audio->advancedEnabled();
}

void Player::setTransitionsEnabled(bool enabled) {
  if (enabled == m_transitionsEnabled)
    return;
  m_transitionsEnabled = enabled;
  QSettings().setValue(QStringLiteral("transitions/enabled"), enabled);
  if (!enabled)
    cancelTransition();
  m_transitionStatus.clear();
  emit transitionsChanged();
}

void Player::setTrimSilenceEnabled(bool enabled) {
  if (enabled == m_trimSilenceEnabled)
    return;
  m_trimSilenceEnabled = enabled;
  QSettings().setValue(QStringLiteral("transitions/trimSilence"), enabled);
  cancelTransition();
  m_transitionStatus.clear();
  emit transitionsChanged();
}

void Player::setTransitionEffect(const QString &effect) {
  if (effect == m_transitionEffect ||
      (effect != QLatin1String("random") &&
       tonal::playback::transitionEffectFromId(effect.toStdString()) == tonal::playback::TransitionEffect::Count))
    return;
  m_transitionEffect = effect;
  QSettings().setValue(QStringLiteral("transitions/effect"), effect);
  emit transitionsChanged();
}

void Player::setTransitionSeconds(int seconds) {
  seconds = tonal::playback::clampTransitionSeconds(seconds);
  if (seconds == m_transitionSeconds)
    return;
  m_transitionSeconds = seconds;
  QSettings().setValue(QStringLiteral("transitions/seconds"), seconds);
  emit transitionsChanged();
}

void Player::setTransitionIntroSeconds(int seconds) {
  seconds = tonal::playback::clampTransitionSeconds(seconds);
  if (seconds == m_transitionIntroSeconds)
    return;
  m_transitionIntroSeconds = seconds;
  QSettings().setValue(QStringLiteral("transitions/introSeconds"), seconds);
  emit transitionsChanged();
}

void Player::setTransitionCurve(const QString &curve) {
  if (curve != QLatin1String("equal-power") && curve != QLatin1String("linear") && curve != QLatin1String("adaptive"))
    return;
  if (curve == m_transitionCurve)
    return;
  m_transitionCurve = curve;
  QSettings().setValue(QStringLiteral("transitions/curve"), curve);
  if (m_audio)
    m_audio->setTransitionCurve(int(tonal::playback::transitionCurveFromId(curve.toStdString())));
  emit transitionsChanged();
}

void Player::setTransitionIntensity(double intensity) {
  intensity = qBound(0.0, intensity, 1.0);
  if (qAbs(intensity - m_transitionIntensity) < 0.005)
    return;
  m_transitionIntensity = intensity;
  QSettings().setValue(QStringLiteral("transitions/intensity"), intensity);
  if (m_audio)
    m_audio->setTransitionIntensity(float(intensity));
  emit transitionsChanged();
}

// Pulos, seleções, seeks e troca de aparelho não terminam com efeito: o que
// já estava sendo mesclado é descartado e a próxima carga limpa o buffer.
void Player::cancelTransition() {
  m_transitionGuard.restart();
  if (m_audio && m_audio->transitionState() != 0)
    m_audio->cancelTransition();
}

// O motor responde depois (outra thread): aceito, mesclando, concluído ou
// abortado com o motivo. Só uma mescla concluída com B audível vira status.
void Player::updateTransitionResult() {
  if (!m_audio || !m_transitionRequest)
    return;
  const auto trace = m_audio->transitionTrace();
  const auto request = m_transitionRequest;
  if (quint64(trace.value("rejectedRequest").toLongLong()) == request) {
    // Recusado pelo mixer: nada foi armado; outra tentativa fica possível.
    m_transitionRequest = 0;
    m_transitionArmedSeq = -1;
    m_transitionArmedUri.clear();
    m_transitionGuard.restart();
    return;
  }
  if (quint64(trace.value("id").toLongLong()) != request) {
    // O pedido nunca chegou ao mixer (fonte trocada, arquivo local).
    if (m_transitionRequestClock.isValid() && m_transitionRequestClock.elapsed() > 3000 &&
        m_audio->transitionState() == 0) {
      m_transitionRequest = 0;
      m_transitionArmedSeq = -1;
      m_transitionArmedUri.clear();
    }
    return;
  }
  const auto phase = trace.value("phase").toString();
  if ((phase != QLatin1String("completed") && phase != QLatin1String("aborted")) || m_transitionShown == request)
    return;
  m_transitionShown = request;
  m_transitionRequest = 0;
  if (phase == QLatin1String("completed") && !trace.value("overlapVerified").toBool() &&
      (trace.value("trimmedA").toLongLong() > 0 || trace.value("trimmedB").toLongLong() > 0)) {
    m_transitionStatus = tr("Silêncio removido: %1 s no fim e %2 s no começo")
                             .arg(trace.value("trimmedA").toLongLong() / 1000.0, 0, 'f', 1)
                             .arg(trace.value("trimmedB").toLongLong() / 1000.0, 0, 'f', 1);
  } else if (phase == QLatin1String("completed") && trace.value("overlapVerified").toBool()) {
    const auto id = QString::fromLatin1(
        tonal::playback::transitionEffectId(tonal::playback::TransitionEffect(trace.value("effect").toInt())).data());
    for (const auto &entry : transitionEffects())
      if (entry.toMap().value("id") == id)
        m_transitionStatus = tr("Última transição: %1").arg(entry.toMap().value("name").toString());
  } else {
    // Cancelamentos (pulo, seek, seleção) não mudam o status.
    const auto reason = trace.value("reason").toString();
    if (reason == QLatin1String("next-not-prepared"))
      m_transitionStatus = tr("Última troca sem efeito: a próxima música não chegou a tempo");
    else if (reason == QLatin1String("no-exact-boundary"))
      m_transitionStatus = tr("Última troca sem efeito: o começo da próxima não foi identificado");
    else
      return;
  }
  emit transitionsChanged();
}

void Player::maybeArmTransition() {
  updateTransitionResult();
  if ((!m_transitionsEnabled && !m_trimSilenceEnabled) || !m_audio || localPlayback() || !m_isPlaying ||
      !playingHere() || m_trackUri.isEmpty() || m_durationMs <= 0 ||
      m_repeatWanted == QLatin1String("track") || !m_audio->spotifyPipeActive() || m_transitionRequest)
    return;
  // Cada ocorrência no PCM tem sua transição, inclusive a mesma música duas
  // vezes seguidas. A faixa exibida (duração) precisa descrever a ocorrência
  // que o motor está lendo; sem marcadores, vale a URI.
  const bool markers = m_audio->spotifyTrackMarkers();
  const auto sequence = qint64(m_audio->spotifyTrackSequence());
  if (markers ? (m_trackInfoSeq != sequence || m_transitionArmedSeq == sequence)
              : m_transitionArmedUri == m_trackUri)
    return;
  // 1: lendo/aguardando a mescla; 2: mesclando. 3 é só o atraso da anterior.
  const int state = m_audio->transitionState();
  if (state == 1 || state == 2)
    return;
  // Logo após seek, troca de faixa ou pulo a posição ainda está assentando.
  if (m_transitionGuard.isValid() && m_transitionGuard.elapsed() < 2500)
    return;
  // Última música conhecida sem repetição: termina normalmente.
  if (m_queueTrack == m_trackUri && !m_queuePartial && m_queue.isEmpty() &&
      m_repeatWanted == QLatin1String("off"))
    return;
  // Posição exata: quadros desta faixa lidos desde o marcador de começo de
  // faixa do librespot. A da Web API é extrapolada e pode errar em segundos;
  // fica só como reserva (sem marcador ou depois de um seek). O som está atrás
  // do que foi lido pelo atraso da pré-rolagem anterior.
  const int engine = m_audio->spotifyTrackPositionMs();
  const bool exact = engine >= 0 && engine <= m_durationMs + 2000;
  const int upcoming = qMax(0, m_durationMs - (exact ? engine : positionMs()));
  const int audible = upcoming + m_audio->transitionLatencyMs();
  const auto plan = m_transitionsEnabled
      ? tonal::playback::planTransition(m_transitionSeconds, m_transitionIntroSeconds, m_durationMs, audible, upcoming)
      : tonal::playback::planSilenceTrim(m_durationMs, audible, upcoming);
  if (!plan.arm)
    return;
  auto effect = m_transitionsEnabled
      ? tonal::playback::transitionEffectFromId(m_transitionEffect.toStdString())
      : tonal::playback::TransitionEffect::Fade;
  if (effect == tonal::playback::TransitionEffect::Count)
    effect = tonal::playback::pickRandomTransition(
        tonal::playback::TransitionEffect(m_lastTransition < 0 ? int(tonal::playback::TransitionEffect::Count) : m_lastTransition),
        QRandomGenerator::global()->generate());
  const auto request = m_audio->armTransition(int(effect), int(plan.upcomingMs), int(plan.outroMs), int(plan.introMs), m_trimSilenceEnabled);
  if (!request)
    return;
  m_transitionArmedUri = m_trackUri;
  m_transitionArmedSeq = markers ? sequence : -1;
  m_transitionRequest = request;
  m_transitionRequestClock.restart();
  m_lastTransition = int(effect);
}

QString Player::artistsText() const {
  if (localPlayback())
    return tr("Arquivo local");
  QStringList names;
  for (const QVariant &a : m_artists)
    names << a.toMap().value(QStringLiteral("name")).toString();
  return names.join(QStringLiteral(", "));
}

int Player::positionMs() const {
  if (localPlayback())
    return m_audio->positionMs();
  if (!m_isPlaying || !m_positionClock.isValid())
    return m_positionBase;
  const qint64 pos = m_positionBase + m_positionClock.elapsed();
  return int(m_durationMs > 0 ? qMin<qint64>(pos, m_durationMs) : pos);
}

int Player::displayPositionMs() const {
  const int position = positionMs();
  if (localPlayback() || !m_audio || !playingHere())
    return position;
  return qMax(0, position - m_audio->transitionLatencyMs());
}

void Player::setPositionBase(int ms) {
  m_positionBase = ms;
  m_positionClock.restart();
  emit positionChanged();
}

// ---------------------------------------------------------------- estado

void Player::refresh() {
  if (localPlayback())
    return;
  if (!m_auth->isAuthenticated() || m_requestInFlight)
    return;
  if (m_api->isRateLimited()) {
    scheduleNextPoll();
    return;
  }
  m_requestInFlight = true;
  const auto transportGeneration = m_transportGeneration;
  const auto seekGeneration = m_seekGeneration;
  const auto volumeGeneration = m_volumeGeneration;
  const auto volumeRouteGeneration = m_volumeRouteGeneration;
  m_api->get(QStringLiteral("/me/player"),
             {{QStringLiteral("additional_types"), QStringLiteral("episode")}},
             [this, transportGeneration, seekGeneration, volumeGeneration, volumeRouteGeneration](int status, const QJsonDocument &doc) {
               m_requestInFlight = false;
               if (transportGeneration != m_transportGeneration ||
                   seekGeneration != m_seekGeneration ||
                   volumeRouteGeneration != m_volumeRouteGeneration) {
                 refreshSoon(250);
                 return;
               }
               if (status == 200 && doc.isObject())
                 applyState(doc.object(), volumeGeneration == m_volumeGeneration);
               else if (status == 204)
                 clearState(); // nada tocando em nenhum dispositivo
               scheduleNextPoll();
             });
}

void Player::scheduleNextPoll() {
  if (m_api->isRateLimited()) {
    m_pollTimer.start(60000);
    return;
  }
  if (!m_isPlaying) {
    m_pollTimer.stop();
    return;
  }
  int interval = playingHere() ? 60000 : 30000;
  if (m_durationMs > 0) {
    const int remaining = m_durationMs - positionMs();
    if (remaining > 0 && remaining < interval)
      interval = remaining + 600;
  }
  m_pollTimer.start(interval);
}

void Player::refreshSoon(int ms) {
  if (!m_pollTimer.isActive() || m_pollTimer.remainingTime() > ms)
    m_pollTimer.start(ms);
}

void Player::applyState(const QJsonObject &obj, bool acceptVolume) {
  if (localPlayback())
    return;
  const bool remotePlaying = obj.value(QStringLiteral("is_playing")).toBool();
  if (tonal::playback::shouldPreserveRestoredState(m_restoredPending, remotePlaying))
    return;
  if (m_restoredPending)
    clearRestoredPending();
  const QJsonObject item = obj.value(QStringLiteral("item")).toObject();
  const QString uri = item.value(QStringLiteral("uri")).toString();
  if (awaitingResume(uri, remotePlaying))
    return;
  if (m_deviceQueueKnown && !uri.isEmpty() && uri != m_trackUri) {
    const auto stillKnown = [&](const QVariantList &rows) {
      for (const auto &row : rows)
        if (row.toMap().value(QStringLiteral("uri")).toString() == uri)
          return true;
      return false;
    };
    if (!stillKnown(m_orderedRows) && !stillKnown(m_queue))
      m_deviceQueueKnown = false;
  }

  const bool sameTrack = uri == m_trackUri;
  const bool wasPlaying = m_isPlaying;
  const int displayedPosition = positionMs();
  if (uri != m_trackUri) {
    cancelSeek();
    m_transitionGuard.restart();
    m_trackUri = uri;
    m_trackName = item.value(QStringLiteral("name")).toString();
    m_durationMs = item.value(QStringLiteral("duration_ms")).toInt();
    m_artists.clear();

    QJsonArray images;
    if (item.contains(QStringLiteral("album"))) {
      const QJsonObject album = item.value(QStringLiteral("album")).toObject();
      m_albumName = album.value(QStringLiteral("name")).toString();
      m_albumUri = album.value(QStringLiteral("uri")).toString();
      images = album.value(QStringLiteral("images")).toArray();
      for (const QJsonValue &a :
           item.value(QStringLiteral("artists")).toArray()) {
        const QJsonObject artist = a.toObject();
        m_artists << QVariantMap{
            {QStringLiteral("name"),
             artist.value(QStringLiteral("name")).toString()},
            {QStringLiteral("id"),
             artist.value(QStringLiteral("id")).toString()},
            {QStringLiteral("uri"),
             artist.value(QStringLiteral("uri")).toString()},
        };
      }
    } else {
      const QJsonObject show = item.value(QStringLiteral("show")).toObject();
      m_albumName = show.value(QStringLiteral("name")).toString();
      m_albumUri = show.value(QStringLiteral("uri")).toString();
      images = item.value(QStringLiteral("images")).toArray();
      m_artists << QVariantMap{{QStringLiteral("name"), m_albumName}};
    }
    m_coverUrl = pickImage(images, 64);
    m_coverUrlLarge = pickImage(images, 300);
    emit trackChanged();
    checkLiked();
  }

  const QJsonObject device = obj.value(QStringLiteral("device")).toObject();
  const QJsonObject context = obj.value(QStringLiteral("context")).toObject();
  m_isPlaying = obj.value(QStringLiteral("is_playing")).toBool();
  if (obj.contains(QStringLiteral("shuffle_state")))
    m_shuffle = obj.value(QStringLiteral("shuffle_state")).toBool();
  // Repetição: logo depois de uma troca do usuário ou de uma nova seleção (que
  // o librespot zera até reapplyRepeat chegar), um GET antigo não manda.
  const QString remoteRepeat =
      obj.value(QStringLiteral("repeat_state")).toString(QStringLiteral("off"));
  const bool repeatSettling = m_repeatClock.isValid() && m_repeatClock.elapsed() < 3000;
  const bool selectionLoading = m_selectionClock.isValid() && m_selectionClock.elapsed() < 4000;
  if (!repeatSettling && !(selectionLoading && m_repeatWanted != QLatin1String("off")))
    m_repeatMode = m_repeatWanted = remoteRepeat;
  const auto previousContext = m_contextUri;
  const auto reportedContext = context.value(QStringLiteral("uri")).toString();
  const QString deviceId = device.value(QStringLiteral("id")).toString();
  const bool volumeRouteChanged = deviceId != m_activeDeviceId;
  if (!reportedContext.isEmpty() || volumeRouteChanged) {
    const QString canonical = QString::fromStdString(
        tonal::playback::canonicalContextUri(reportedContext.toStdString()));
    if (!m_contextUri.isEmpty() && canonical != m_contextUri)
      m_contextTitle.clear();
    m_contextUri = canonical.isEmpty() ? reportedContext : canonical;
  }
  if (m_contextUri.startsWith("spotify:user:") && m_contextUri.contains(":playlist:"))
    m_contextUri = "spotify:playlist:" + m_contextUri.section(':', -1);
  if (m_contextTitle.isEmpty() && m_contextUri.startsWith(QLatin1String("spotify:album:")))
    m_contextTitle = m_albumName;
  if (volumeRouteChanged)
    cancelVolume();
  m_activeDeviceId = deviceId;
  m_activeDeviceName = device.value(QStringLiteral("name")).toString();
  if (!sameTrack || previousContext != m_contextUri || volumeRouteChanged)
    refreshQueue();
  m_librespot->setPlaybackExpected(m_isPlaying && playingHere());
  // Connect controls can arrive without a matching librespot debug command.
  // Reconcile the physical sink with confirmed session state as a fallback.
  // Give recent local controls time to settle; a stale GET must not undo pause.
  if (m_audio && (!m_transportIntentClock.isValid() ||
                  m_transportIntentClock.elapsed() >= 2000))
    m_audio->setSpotifyPaused(!m_isPlaying || !playingHere());
  emit stateChanged();

  if (device.contains(QStringLiteral("volume_percent")) &&
      !device.value(QStringLiteral("volume_percent")).isNull() &&
      (acceptVolume || volumeRouteChanged) && m_pendingVolume < 0 &&
      !m_volumeInFlight && (!m_volumeIntentClock.isValid() ||
                            m_volumeIntentClock.elapsed() >= 3000)) {
    const int v = qBound(0, device.value(QStringLiteral("volume_percent")).toInt(), 100);
    // Logo após o motor voltar (reinício automático, nova sessão), o Spotify
    // informa o volume inicial do motor; um salto grande não foi pedido aqui.
    if (v != m_volume && playingHere() && m_engineReadyClock.isValid() &&
        m_engineReadyClock.elapsed() < 15000 && qAbs(v - m_volume) > 10) {
      reassertVolume();
    } else if (v != m_volume) {
      m_volume = v;
      if (playingHere())
        QSettings().setValue(QStringLiteral("player/volume"), m_volume);
      emit volumeChanged();
    }
  }

  const int remote = obj.value(QStringLiteral("progress_ms")).toInt();
  if (!seekSettling(remote)) {
    const bool smallBackward = sameTrack && wasPlaying && m_isPlaying && remote < displayedPosition && displayedPosition - remote <= 1500;
    setPositionBase(smallBackward ? displayedPosition : remote);
  }
  // A faixa informada descreve a ocorrência que o motor lê quando a posição
  // do Spotify bate com a contagem de PCM desde o último marcador.
  if (m_audio && playingHere()) {
    const int engine = m_audio->spotifyTrackPositionMs();
    if (engine >= 0 && qAbs(engine - remote) < 4000)
      m_trackInfoSeq = qint64(m_audio->spotifyTrackSequence());
    else if (!sameTrack || (engine >= 0 && remote + 4000 < engine))
      m_trackInfoSeq = -1;
  }
  if (m_isPlaying)
    m_tickTimer.start();
  else
    m_tickTimer.stop();
  if (!sameTrack || previousContext != m_contextUri || wasPlaying != m_isPlaying)
    scheduleMemorySave(sameTrack ? 1200 : 400);
}

static void noteResume(tonal::diagnostics::Level level, const QString &text) {
  tonal::diagnostics::note(level, "retomada", text.toUtf8().constData());
}

// Entre o comando de retomada e a primeira resposta do Spotify com a música tocando,
// respostas vazias, pausadas ou de outra faixa são anteriores ao comando. Devolve true
// enquanto a resposta deve ser ignorada.
bool Player::awaitingResume(const QString &uri, bool playing) {
  if (!m_unconfirmed)
    return false;
  const auto known = [&] {
    for (const auto &row : m_unconfirmed->queue)
      if (QString::fromStdString(row.uri) == uri)
        return true;
    return false;
  }();
  const bool expired = !m_unconfirmedClock.isValid() || m_unconfirmedClock.elapsed() >= m_resumeConfirmMs;
  if ((playing && known) || (expired && (playing || known))) {
    m_unconfirmed.reset();
    m_unconfirmedRetried = false;
    if (known)
      noteResume(tonal::diagnostics::Level::Ok, QStringLiteral("Reprodução retomada no ponto salvo e com a fila"));
    return false;
  }
  if (!expired) {
    refreshSoon(3000);
    return true;
  }
  // O motor aceitou o comando, mas não carregou nada: tenta uma vez pela fila explícita
  // e, se nem assim, fica pausado com a fila e a posição prontas para o próximo Reproduzir.
  auto snap = *m_unconfirmed;
  m_unconfirmed.reset();
  if (snap.queue.size() > 1)
    snap.queueOrdered = true;
  const bool retry = !m_unconfirmedRetried && m_librespot->state() == LibrespotProcess::Ready;
  m_restoredSnapshot = snap;
  m_restoredPending = true;
  m_deferredRestorePlay = false;
  if (retry) {
    noteResume(tonal::diagnostics::Level::Warn, QStringLiteral("O motor não confirmou a retomada; nova tentativa com a fila salva"));
    resumeRestoredPlayback();
    m_unconfirmedRetried = true;
    return true;
  }
  m_unconfirmedRetried = false;
  noteResume(tonal::diagnostics::Level::Error, QStringLiteral("Retomada não confirmada; fila e posição guardadas"));
  applyRestoredSnapshotToUi(m_restoredSnapshot);
  emit message(tr("O Spotify não confirmou a retomada. A fila e a posição foram guardadas; toque em Reproduzir."));
  return true;
}

void Player::trackResume(const tonal::playback::PlaybackSnapshot &snap) {
  m_unconfirmed = snap;
  noteResume(tonal::diagnostics::Level::Info, QStringLiteral("Retomada pedida: posição %1 s, música %2 de %3")
                                                  .arg(snap.positionMs / 1000).arg(snap.queueIndex + 1).arg(snap.queue.size()));
  m_unconfirmedClock.restart();
  m_unconfirmedRetried = false;
}

// Guarda a fila, a faixa e a posição conhecidas para voltar a um motor vazio.
bool Player::holdForResume() {
  if (m_restoredPending)
    return true;
  if (localPlayback() || m_trackUri.isEmpty())
    return false;
  auto origin = tonal::playback::QueueOrigin::Known;
  auto snap = buildMemorySnapshot(&origin);
  if (origin != tonal::playback::QueueOrigin::Known)
    snap = tonal::playback::mergePlaybackMemory(m_memory.loadSnapshot(), snap, origin);
  if (!snap.valid() || snap.mode != "spotify")
    return false;
  m_unconfirmed.reset();
  m_restoredSnapshot = snap;
  m_restoredPending = true;
  m_deferredRestorePlay = false;
  return true;
}

void Player::clearState() {
  cancelVolume();
  if (m_auth->isAuthenticated() && awaitingResume({}, false))
    return;
  if (m_restoredPending && m_auth->isAuthenticated()) {
    m_isPlaying = false;
    m_tickTimer.stop();
    m_activeDeviceId.clear();
    m_activeDeviceName.clear();
    emit stateChanged();
    return;
  }
  const bool hadTrack = hasTrack();
  m_isPlaying = false;
  m_tickTimer.stop();
  m_activeDeviceId.clear();
  m_activeDeviceName.clear();
  emit stateChanged();
  if (hadTrack && !m_auth->isAuthenticated()) {
    m_contextUri.clear();
    m_contextTitle.clear();
    m_queueContext.clear();
    m_queue.clear();
    m_orderedRows.clear();
    m_deviceQueueKnown = false;
    ++m_queueRevision;
    emit queueChanged();
    m_trackUri.clear();
    m_trackName.clear();
    m_artists.clear();
    m_coverUrl.clear();
    m_coverUrlLarge.clear();
    m_durationMs = 0;
    emit trackChanged();
  }
}

void Player::checkLiked() {
  if (!m_trackUri.startsWith(QLatin1String("spotify:track:"))) {
    if (m_liked) {
      m_liked = false;
      emit likedChanged();
    }
    return;
  }
  const QString uri = m_trackUri;
  m_api->get(QStringLiteral("/me/library/contains"),
             {{QStringLiteral("uris"), uri}},
             [this, uri](int status, const QJsonDocument &doc) {
               if (status != 200 || uri != m_trackUri)
                 return;
               const bool liked = doc.isArray() && doc.array().at(0).toBool();
               if (liked != m_liked) {
                 m_liked = liked;
                 emit likedChanged();
               }
             });
}

void Player::refreshQueue() {
  if (m_restoredPending) {
    emit queueRefreshFinished(200);
    return;
  }
  if (queueFromOrderedRows())
    return;
  const auto generation = m_transportGeneration;
  const auto current = m_trackUri;
  const auto device = targetDeviceForPlay();
  const auto context = m_contextUri;
  const bool catalog = context.startsWith("spotify:album:") || context.startsWith("spotify:playlist:");
  const bool shuffled = m_shuffle;
  const auto key = QStringList{current, device, context, QString::number(generation), QString::number(shuffled)};
  if (key == m_queueReadKey)
    return;
  m_queueReadKey = key;
  const auto serial = ++m_queueReadSerial;
  auto valid = [this, generation, current, device, context, shuffled] {
    return generation == m_transportGeneration && current == m_trackUri &&
           device == targetDeviceForPlay() && context == m_contextUri && shuffled == m_shuffle;
  };
  auto finish = [this, serial, valid](int status, QVariantList rows, bool partial) {
    if (serial != m_queueReadSerial)
      return;
    m_queueReadKey.clear();
    if (!valid()) {
      emit queueRefreshFinished(409);
      return;
    }
    if (status == 200)
      publishQueue(std::move(rows), partial);
    emit queueRefreshFinished(status);
  };
  m_api->get("/me/player/queue", {}, [this, serial, valid, finish, current, context, catalog, shuffled]
             (int status, const QJsonDocument &doc) {
    if (serial != m_queueReadSerial)
      return;
    const auto object = doc.object();
    const auto reported = object["currently_playing"].toObject()["uri"].toString();
    if (!valid() || (status == 200 && !reported.isEmpty() && reported != current)) {
      finish(409, {}, true);
      return;
    }
    if (status != 200) {
      finish(status, {}, true);
      return;
    }
    QVariantList observed;
    for (const auto &value : object["queue"].toArray())
      if (value.isObject()) observed << simplifyItem(value.toObject());
    if (!catalog || shuffled) {
      const bool partial = catalog || observed.size() >= 20;
      finish(200, std::move(observed), partial);
      return;
    }

    auto merge = [finish, observed, current](const QVariantList &rows, bool complete) mutable {
      // Keep the service's exact front (including manual additions), then append
      // the catalog tail only after a unique, consecutive match.
      qsizetype best = -1, suffix = -1;
      for (qsizetype i = 0; i < rows.size(); ++i) {
        if (rows[i].toMap().value("uri") != current)
          continue;
        for (qsizetype count = qMin(observed.size(), rows.size() - i - 1); count >= 0; --count) {
          if (count == 0 && !observed.isEmpty())
            break;
          bool matches = true;
          for (qsizetype j = 0; j < count && matches; ++j)
            matches = observed[observed.size()-count+j].toMap().value("uri") == rows[i+1+j].toMap().value("uri");
          if (!matches)
            continue;
          if (count > best) {
            best = count;
            suffix = i + 1 + count;
          } else if (count == best) {
            suffix = -1;
          }
          break;
        }
      }
      if (suffix < 0 || (best < observed.size() && best < 2)) {
        finish(200, std::move(observed), true);
        return;
      }
      const auto total = observed.size() + rows.size() - suffix;
      observed += rows.mid(suffix, qMax<qsizetype>(0, 499 - observed.size()));
      finish(200, observed.mid(0, 499), !complete || total > 499);
    };

    if (m_queueCatalogUri == context && m_queueCatalogAge.isValid() && m_queueCatalogAge.elapsed() < 60000) {
      merge(m_queueCatalogRows, true);
      return;
    }
    const auto id = context.section(':', -1);
    const auto path = context.startsWith("spotify:album:") ? "/albums/" + id : "/playlists/" + id + "/items?limit=50";
    loadContextQueue(path, context, [this, serial, valid]{return serial == m_queueReadSerial && valid();},
      [this, context, serial, valid, merge](QVariantList rows, bool complete) mutable {
        if (serial == m_queueReadSerial && valid() && complete) {
          m_queueCatalogUri = context;
          m_queueCatalogRows = rows;
          m_queueCatalogAge.restart();
        }
        merge(rows, complete);
      });
  });
}

void Player::loadContextQueue(const QString &path, const QString &context,
                              std::function<bool()> valid, std::function<void(QVariantList,bool)> done,
                              QVariantList rows, QJsonObject album, int page) {
  m_api->get(path, {}, [this, path, context, valid, done, rows=std::move(rows), album, page]
             (int status, const QJsonDocument &doc) mutable {
    if (!valid() || status != 200) {
      done(std::move(rows), false);
      return;
    }
    auto data = doc.object();
    if (data.contains("tracks") && context.startsWith("spotify:album:")) {
      album = data;
      data = data["tracks"].toObject();
      album.remove("tracks");
    }
    for (const auto &value : data["items"].toArray()) {
      auto item = value.toObject();
      if (item.contains("item")) item = item["item"].toObject();
      else if (item.contains("track")) item = item["track"].toObject();
      if (!item["uri"].toString().startsWith("spotify:track:") || item["is_local"].toBool() ||
          (item.contains("is_playable") && !item["is_playable"].toBool())) continue;
      if (!item.contains("album") && !album.isEmpty()) item["album"] = album;
      if (rows.size() < 2000) rows << simplifyItem(item);
    }
    const auto next = data["next"].toString();
    if (!next.isEmpty() && next != path && page < 39 && rows.size() < 2000) {
      loadContextQueue(next, context, valid, done, std::move(rows), album, page + 1);
      return;
    }
    done(std::move(rows), next.isEmpty());
  });
}

void Player::refreshDevices() {
  m_api->get(
      QStringLiteral("/me/player/devices"), {},
      [this](int status, const QJsonDocument &doc) {
        if (status != 200)
          return;
        m_devices.clear();
        for (const QJsonValue &v :
             doc.object().value(QStringLiteral("devices")).toArray()) {
          const QJsonObject d = v.toObject();
          m_devices << QVariantMap{
              {QStringLiteral("id"), d.value(QStringLiteral("id")).toString()},
              {QStringLiteral("name"),
               d.value(QStringLiteral("name")).toString()},
              {QStringLiteral("type"),
               d.value(QStringLiteral("type")).toString()},
              {QStringLiteral("active"),
               d.value(QStringLiteral("is_active")).toBool()},
              {QStringLiteral("local"),
               d.value(QStringLiteral("name")).toString() ==
                   m_librespot->deviceName()},
          };
        }
        emit devicesChanged();
      });
}

void Player::findLocalDevice(int attemptsLeft) {
  if (!m_auth->isAuthenticated() || attemptsLeft <= 0)
    return;
  // O dispositivo do librespot demora alguns segundos para aparecer na API.
  m_api->get(QStringLiteral("/me/player/devices"), {},
             [this, attemptsLeft](int status, const QJsonDocument &doc) {
               if (status == 200) {
                 for (const QJsonValue &v :
                      doc.object().value(QStringLiteral("devices")).toArray()) {
                   const QJsonObject d = v.toObject();
                   if (d.value(QStringLiteral("name")).toString() ==
                       m_librespot->deviceName()) {
                     const QString id =
                         d.value(QStringLiteral("id")).toString();
                     if (id != m_localDeviceId) {
                       m_localDeviceId = id;
                       if (!m_orderedRows.isEmpty() && m_orderedQueueDevice.isEmpty())
                         m_orderedQueueDevice = id;
                       emit localDeviceChanged();
                       emit stateChanged();
                     }
                     if (m_deferredRestorePlay && m_restoredPending)
                       resumeRestoredPlayback();
                     else if (!m_resumeBody.isEmpty())
                       resumeAfterEngineRestart();
                     return;
                   }
                 }
               }
               QTimer::singleShot(1500, this, [this, attemptsLeft] {
                 findLocalDevice(attemptsLeft - 1);
               });
             });
}

// ---------------------------------------------------------------- queda do
// motor

// Quando a sessão do librespot cai, o Spotify perde a reprodução deste
// dispositivo e o motor novo sobe parado. Guardamos onde estava para retomar
// assim que o dispositivo reaparecer.
void Player::rememberForResume() {
  if (!m_resumeBody.isEmpty())
    return;
  // Faixas puladas por falta de chave: retoma pela primeira, do começo.
  const QString failed = m_librespot->takeFailedTrack();
  if (m_unconfirmed) {
    // Caiu antes de tocar o que foi restaurado: a retomada recomeça sozinha no motor novo,
    // da mesma posição e com a mesma fila.
    m_restoredSnapshot = *m_unconfirmed;
    m_unconfirmed.reset();
    m_restoredPending = true;
    m_deferredRestorePlay = m_isPlaying;
    m_isPlaying = false;
    m_tickTimer.stop();
    setPositionBase(m_restoredSnapshot.positionMs);
    emit stateChanged();
    return;
  }
  if (!m_isPlaying && playingHere()) {
    holdForResume(); // pausado: o próximo Reproduzir leva a fila ao motor novo
    return;
  }
  if (!m_isPlaying || !playingHere() || m_trackUri.isEmpty())
    return;
  const QString track = failed.isEmpty() ? m_trackUri : failed;
  // A que falhou pode ser a própria faixa que tocava: volta ao último ponto confirmado dela.
  const int resumeAt = failed.isEmpty() ? positionMs() : failed == m_trackUri ? m_positionBase : 0;
  QJsonObject body{{QStringLiteral("position_ms"), resumeAt}};
  const QJsonObject offset{{QStringLiteral("uri"), track}};
  const bool knownOrder = m_orderedQueueDevice == m_localDeviceId &&
                          !m_orderedRows.isEmpty() && m_lastUris.contains(track);
  if (!knownOrder && !m_contextUri.isEmpty() && m_contextUri != "spotify:web-api") {
    body.insert(QStringLiteral("context_uri"), m_contextUri);
    body.insert(QStringLiteral("offset"), offset);
  } else if (m_lastUris.contains(track)) {
    // Lista solta (busca, populares): manda a lista toda para manter o que vem
    // depois. Com "uris" usamos offset por posição, o mesmo formato do
    // playUris.
    body.insert(QStringLiteral("uris"), QJsonArray::fromStringList(m_lastUris));
    body.insert(QStringLiteral("offset"),
                QJsonObject{{QStringLiteral("position"),
                             int(m_lastUris.indexOf(track))}});
  } else {
    QJsonArray uris{track};
    if (failed.isEmpty() && m_queueTrack == m_trackUri)
      for (const QVariant &row : std::as_const(m_queue)) {
        const QString uri = row.toMap().value(QStringLiteral("uri")).toString();
        if (!uri.isEmpty() && uris.size() < tonal::playback::kQueueMaxEntries)
          uris.append(uri);
      }
    body.insert(QStringLiteral("uris"), uris);
  }
  m_resumeBody = body;
  ++m_resumeGeneration;
  m_resumeInFlight = false;
  m_resumeAttempts = 0;
  m_resumeShuffle = m_shuffle;
  m_resumeRepeat = m_repeatMode;
}

void Player::resumeAfterEngineRestart() {
  if (m_resumeBody.isEmpty() || m_resumeInFlight || m_localDeviceId.isEmpty())
    return;
  const QJsonObject body = m_resumeBody;
  const auto generation = m_resumeGeneration;
  m_resumeInFlight = true;
  ++m_resumeAttempts;
  const bool shuffle = m_resumeShuffle;
  const QString repeat = m_resumeRepeat;
  m_api->put(
      QStringLiteral("/me/player/play"),
      {{QStringLiteral("device_id"), m_localDeviceId}}, QJsonDocument(body),
      [this, shuffle, repeat, generation](int status, const QJsonDocument &) {
        if (generation != m_resumeGeneration)
          return;
        m_resumeInFlight = false;
        if (status >= 200 && status < 300) {
          m_resumeBody = {};
          m_resumeAttempts = 0;
          // O motor novo começa com aleatório e repetição desligados.
          if (shuffle)
            m_api->put(QStringLiteral("/me/player/shuffle"),
                       {{QStringLiteral("state"), true}}, {});
          if (repeat != QLatin1String("off"))
            m_api->put(QStringLiteral("/me/player/repeat"),
                       {{QStringLiteral("state"), repeat}}, {});
        } else if ((status == 0 || status == 404 || status >= 500) &&
                   m_resumeAttempts < 3) {
          QTimer::singleShot(1500 * m_resumeAttempts, this, [this, generation] {
            if (generation == m_resumeGeneration && !m_resumeBody.isEmpty() &&
                m_librespot->state() == LibrespotProcess::Ready)
              findLocalDevice(3);
          });
        } else
          emit message(tr("Não foi possível retomar a faixa. Sua posição foi "
                          "preservada; tente Reproduzir novamente."));
        refreshSoon(500);
      },
      [this, generation] {
        return generation == m_resumeGeneration && !localPlayback() &&
               m_auth->isAuthenticated();
      });
}

void Player::cancelResume() {
  m_unconfirmed.reset();
  ++m_resumeGeneration;
  m_resumeBody = {};
  m_resumeInFlight = false;
  m_resumeAttempts = 0;
}

// ---------------------------------------------------------------- comandos

QString Player::targetDeviceForPlay() const {
  // Igual ao app oficial: se algo já está ativo (celular, outro PC), toca lá.
  // Se nada está ativo, toca aqui no librespot.
  if (!m_activeDeviceId.isEmpty())
    return m_activeDeviceId;
  return m_localDeviceId;
}

void Player::sendPlay(const QJsonObject &body, const QString &deviceId,
                      bool retried, bool ordered) {
  if (deviceId.isEmpty() &&
      (m_librespot->state() == LibrespotProcess::Starting ||
       m_librespot->state() == LibrespotProcess::Crashed)) {
    if (!body.isEmpty()) {
      cancelResume();
      m_resumeBody = body;
      m_resumeShuffle = m_shuffle;
      m_resumeRepeat = m_repeatMode;
    }
    if (m_librespot->state() == LibrespotProcess::Crashed)
      m_librespot->restart();
    emit message(tr("Reconectando o áudio; a faixa escolhida tocará quando o "
                    "motor estiver pronto."));
    return;
  }
  QVariantMap q;
  if (!deviceId.isEmpty())
    q.insert(QStringLiteral("device_id"), deviceId);
  if (!body.isEmpty()) {
    m_queueEditPending = false;
    m_queueEditInFlight = 0;
    cancelSeek();
    m_selectionClock.restart();
    if (!ordered) {
      // Seleção comum (álbum, playlist, busca): a fila do mix deixa de valer.
      m_orderedRows.clear();
      const QString nextCtx = body.value(QStringLiteral("context_uri")).toString();
      m_contextUri = QString::fromStdString(
          tonal::playback::canonicalContextUri(nextCtx.toStdString()));
      if (m_contextUri.isEmpty())
        m_contextTitle.clear();
      m_queueTrack.clear();
      ++m_queueRevision;
      emit queueChanged();
      emit selectionReplaced();
    }
  }
  const auto intent=++m_transportGeneration;
  m_transportIntentClock.restart();
  m_api->put(
      QStringLiteral("/me/player/play"), q,
      body.isEmpty() ? QJsonDocument() : QJsonDocument(body),
      [this, body, retried, ordered, intent, deviceId](int status, const QJsonDocument &) {
        if(ordered&&intent!=m_transportGeneration)return;
        if(!body.isEmpty()&&status>=200&&status<300){
          reapplyRepeat(deviceId);
          // A faixa pode continuar a mesma ao reaplicar um mix: sem troca de
          // faixa, a fila mostrada também precisa ser atualizada.
          if(ordered)QTimer::singleShot(0,this,&Player::refreshQueue);
        }
        if(ordered&&status>=200&&status<300){QVariantMap query{{"state",false}};if(!deviceId.isEmpty())query["device_id"]=deviceId;m_api->put("/me/player/shuffle",query,{},[this,intent](int s,const QJsonDocument&){if(intent!=m_transportGeneration)return;if(s>=200&&s<300){m_shuffle=false;emit stateChanged();}else emit message(tr("Não foi possível confirmar a ordem do mix no dispositivo."));});}
        if (status == 404 && !retried && !m_localDeviceId.isEmpty()) {
          // NO_ACTIVE_DEVICE: o dispositivo ativo sumiu, toca aqui.
          sendPlay(body, m_localDeviceId, true, ordered);
          return;
        }
        if (status == 404)
          emit message(tr(
              "Nenhum dispositivo disponível. O motor de áudio está rodando?"));
        else if (status == 403)
          emit message(tr("O Spotify recusou o comando (precisa de Premium)."));
        refreshSoon(500);
      });
}

void Player::togglePlay() {
  emit playbackRequested();
  if (localPlayback()) {
    m_audio->toggleLocalPlay();
    scheduleMemorySave(300);
    return;
  }
  if (m_restoredPending) {
    resumeRestoredPlayback();
    return;
  }
  ++m_transportGeneration;
  m_transportIntentClock.restart();
  if (m_audio)
    m_audio->setSpotifyPaused(m_isPlaying);
  if (m_isPlaying) {
    pause();
    return;
  }


  if (!m_resumeBody.isEmpty() && !m_localDeviceId.isEmpty()) {
    // O motor caiu tocando e já voltou: o Spotify perdeu o estado, então
    // tocamos o que foi guardado.
    m_resumeAttempts = 0;
    resumeAfterEngineRestart();
    return;
  }
  if (m_activeDeviceId.isEmpty() && !m_localDeviceId.isEmpty()) {
    // Nada ativo: a fila e a posição deste aparelho valem mais que a sessão guardada no
    // servidor, que pode ter só a música atual.
    if (holdForResume())
      resumeRestoredPlayback();
    else
      transferTo(m_localDeviceId);
    return;
  }
  m_isPlaying = true;
  m_positionClock.restart();
  m_tickTimer.start();
  emit stateChanged();
  sendPlay({}, targetDeviceForPlay());
}

void Player::pause() {
  emit playbackRequested();
  m_deferredRestorePlay = false;
  if (localPlayback()) {
    if (m_audio->localPlaying())
      m_audio->toggleLocalPlay();
    savePlaybackMemoryNow();
    return;
  }
  if (m_restoredPending) {
    savePlaybackMemoryNow();
    return;
  }
  cancelResume();
  ++m_transportGeneration;
  m_transportIntentClock.restart();
  m_librespot->setPlaybackExpected(false);
  if (m_audio)
    m_audio->setSpotifyPaused(true);
  const int position = positionMs();
  const bool wasPlaying = m_isPlaying;
  m_isPlaying = false;
  m_tickTimer.stop();
  setPositionBase(position);
  emit stateChanged();
  savePlaybackMemoryNow();
  if (wasPlaying)
    m_api->put(QStringLiteral("/me/player/pause"), {}, {},
               [this](int, const QJsonDocument &) { refreshSoon(500); });
}

void Player::next() {
  emit playbackRequested();
  if (localPlayback()) {
    emit message(tr("Abra outro arquivo pelo painel de áudio."));
    return;
  }
  if (m_restoredPending) {
    if (m_restoredSnapshot.mode == "spotify" &&
        m_restoredSnapshot.queueIndex + 1 < int(m_restoredSnapshot.queue.size())) {
      ++m_restoredSnapshot.queueIndex;
      m_restoredSnapshot.current = m_restoredSnapshot.queue[std::size_t(m_restoredSnapshot.queueIndex)];
      m_restoredSnapshot.positionMs = 0;
      skipLeavesTrackRepeat();
      m_restoredSnapshot.repeatMode = m_repeatWanted.toStdString();
      applyRestoredSnapshotToUi(m_restoredSnapshot);
      savePlaybackMemoryNow();
      resumeRestoredPlayback();
    } else if (m_restoredSnapshot.mode == "local") {
      emit message(tr("Abra outro arquivo pelo painel de áudio."));
    }
    return;
  }
  cancelResume();
  cancelSeek();
  cancelTransition();
  skipLeavesTrackRepeat();
  if (m_audio)
    m_audio->flushSpotify();
  m_api->post(QStringLiteral("/me/player/next"), {}, {},
              [this](int, const QJsonDocument &) { refreshSoon(400); });
}

void Player::previous() {
  emit playbackRequested();
  if (localPlayback()) {
    m_audio->seekLocal(0);
    scheduleMemorySave(300);
    return;
  }
  if (m_restoredPending) {
    if (m_restoredSnapshot.mode == "local") {
      m_restoredSnapshot.positionMs = 0;
      setPositionBase(0);
      savePlaybackMemoryNow();
      resumeRestoredPlayback();
      return;
    }
    if (positionMs() > 3000 || m_restoredSnapshot.queueIndex <= 0) {
      m_restoredSnapshot.positionMs = 0;
      setPositionBase(0);
    } else {
      --m_restoredSnapshot.queueIndex;
      m_restoredSnapshot.current = m_restoredSnapshot.queue[std::size_t(m_restoredSnapshot.queueIndex)];
      m_restoredSnapshot.positionMs = 0;
      skipLeavesTrackRepeat();
      m_restoredSnapshot.repeatMode = m_repeatWanted.toStdString();
      applyRestoredSnapshotToUi(m_restoredSnapshot);
    }
    savePlaybackMemoryNow();
    resumeRestoredPlayback();
    return;
  }
  cancelResume();
  cancelTransition();
  // Igual ao app oficial: depois de 3 s volta ao início da faixa.
  if (positionMs() > 3000) {
    seek(0);
    return;
  }
  cancelSeek();
  skipLeavesTrackRepeat();
  m_api->post(QStringLiteral("/me/player/previous"), {}, {},
              [this](int, const QJsonDocument &) { refreshSoon(400); });
}

void Player::seek(int ms) {
  if (localPlayback()) {
    m_audio->seekLocal(ms);
    scheduleMemorySave(400);
    return;
  }
  ms = qBound(0, ms, qMax(0, m_durationMs));
  if (m_restoredPending) {
    m_restoredSnapshot.positionMs = ms;
    setPositionBase(ms);
    scheduleMemorySave(400);
    return;
  }
  // Sem flush aqui: o áudio atual continua até o librespot aplicar o seek, e
  // o próprio "command=Seek(" descarta o buffer antigo nesse instante. Limpar
  // antes só abria um silêncio e depois tocava de novo o trecho antigo.
  cancelTransition();
  if (m_unconfirmed)
    m_unconfirmed->positionMs = ms;
  // Voltar para antes do ponto da transição permite armá-la de novo.
  if (m_durationMs - ms > qMax(m_transitionSeconds, m_transitionIntroSeconds) * 1000 + 1500) {
    m_transitionArmedUri.clear();
    m_transitionArmedSeq = -1;
  }
  ++m_seekGeneration;
  m_seekTarget = ms;
  m_seekClock.restart();
  setPositionBase(ms);
  m_seekTimer.start();
  scheduleMemorySave(600);
}

// Outra faixa ou seleção: um seek pendente ou recente não vale para ela.
void Player::cancelSeek() {
  m_seekTimer.stop();
  m_seekTarget = -1;
}

// Logo depois de um seek, o Spotify ainda pode responder a posição antiga.
// Nesses 3 s, só aceita a posição remota se ela já estiver perto da pedida.
bool Player::seekSettling(int remoteMs) const {
  if (m_seekTarget < 0 || !m_seekClock.isValid() || m_seekClock.elapsed() >= 3000)
    return false;
  const qint64 expected = m_seekTarget + (m_isPlaying ? m_seekClock.elapsed() : 0);
  return qAbs(remoteMs - expected) > 1500;
}

void Player::setVolume(int percent) {
  percent = qBound(0, percent, 100);
  if (percent == m_volume)
    return;
  // Com a pré-rolagem das transições o librespot já está adiantado: o motor
  // compensa o trecho guardado para o novo volume soar na hora.
  if (m_audio && !localPlayback() && playingHere() && m_audio->transitionLatencyMs() > 0)
    m_audio->noteSpotifyVolumeChange(m_volume, percent);
  m_volume = percent;
  ++m_volumeGeneration;
  m_volumeIntentClock.restart();
  if (localPlayback()) {
    m_audio->setLocalVolume(percent);
  } else {
    m_pendingVolume = percent;
    m_volumeDevice = m_activeDeviceId;
  }
  emit volumeChanged();
  if (!m_volumeTimer.isActive())
    m_volumeTimer.start(150);
}

void Player::toggleMute() {
  if (m_volume > 0) {
    QSettings().setValue(QStringLiteral("player/volumeBeforeMute"), m_volume);
    setVolume(0);
  } else {
    setVolume(qBound(1, QSettings().value(QStringLiteral("player/volumeBeforeMute"), 30).toInt(), 100));
  }
}

// Reenvia ao aparelho local o volume que o usuário escolheu.
void Player::reassertVolume() {
  if (localPlayback() || m_activeDeviceId.isEmpty())
    return;
  m_engineReadyClock.invalidate();
  ++m_volumeGeneration;
  m_volumeIntentClock.restart();
  m_pendingVolume = m_volume;
  m_volumeDevice = m_activeDeviceId;
  if (!m_volumeTimer.isActive())
    m_volumeTimer.start(0);
}

void Player::cancelVolume() {
  if (m_volumeTimer.isActive())
    QSettings().setValue(QStringLiteral("player/volume"), m_volume);
  m_volumeTimer.stop();
  m_pendingVolume = -1;
  m_volumeInFlight = false;
  m_volumeDevice.clear();
  m_volumeIntentClock.invalidate();
  ++m_volumeGeneration;
  ++m_volumeRouteGeneration;
}

void Player::dispatchVolume() {
  if (localPlayback() || m_pendingVolume < 0 || m_volumeInFlight)
    return;
  if (m_volumeDevice.isEmpty() || m_volumeDevice != m_activeDeviceId) {
    cancelVolume();
    emit message(tr("Nenhum dispositivo ativo para ajustar o volume."));
    refreshSoon(0);
    return;
  }
  const int delay = m_volumeSentClock.isValid() ? 150 - int(m_volumeSentClock.elapsed()) : 0;
  if (delay > 0) {
    m_volumeTimer.start(delay);
    return;
  }
  const int wanted = std::exchange(m_pendingVolume, -1);
  const auto generation = m_volumeGeneration;
  const auto route = m_volumeRouteGeneration;
  const auto device = m_volumeDevice;
  const QPointer<Player> self(this);
  m_volumeInFlight = true;
  m_volumeSentClock.restart();
  m_api->put(QStringLiteral("/me/player/volume"),
      {{QStringLiteral("volume_percent"), wanted}, {QStringLiteral("device_id"), device}}, {},
      [this, self, generation, route](int status, const QJsonDocument &) {
        if (!self || route != m_volumeRouteGeneration)
          return;
        m_volumeInFlight = false;
        if (m_pendingVolume >= 0) {
          dispatchVolume();
          return;
        }
        if (generation != m_volumeGeneration)
          return;
        if (status >= 200 && status < 300) {
          ++m_volumeGeneration; // invalidate GETs started before this write completed
          m_volumeIntentClock.restart(); // bounded eventual-consistency guard
          refreshSoon(350);
        } else if (status != 499) {
          m_volumeIntentClock.invalidate();
          emit message(tr("Não foi possível ajustar o volume no dispositivo. Tente novamente."));
          refreshSoon(0);
        }
      },
      [this, self, generation, route, device] {
        return self && generation == m_volumeGeneration && route == m_volumeRouteGeneration &&
               !localPlayback() && device == m_activeDeviceId;
      }, true);
}

void Player::toggleShuffle() {
  if (localPlayback())
    return;
  m_shuffle = !m_shuffle;
  emit stateChanged();
  if (m_restoredPending) {
    m_restoredSnapshot.shuffle = m_shuffle;
    savePlaybackMemoryNow();
    return;
  }
  scheduleMemorySave();
  m_api->put(QStringLiteral("/me/player/shuffle"),
             {{QStringLiteral("state"), m_shuffle}}, {},
             [this](int, const QJsonDocument &) {
               refreshSoon(600);
               refreshQueue();
             });
}

void Player::cycleRepeat() {
  if (localPlayback()) {
    emit message(tr("A repetição vale para músicas do Spotify."));
    return;
  }
  const QString previous = m_repeatMode;
  if (m_repeatMode == QLatin1String("off"))
    m_repeatMode = QStringLiteral("context");
  else if (m_repeatMode == QLatin1String("context"))
    m_repeatMode = QStringLiteral("track");
  else
    m_repeatMode = QStringLiteral("off");
  m_repeatWanted = m_repeatMode;
  m_repeatClock.restart();
  emit stateChanged();
  if (m_restoredPending) {
    m_restoredSnapshot.repeatMode = m_repeatMode.toStdString();
    savePlaybackMemoryNow();
    return;
  }
  scheduleMemorySave();
  QVariantMap query{{QStringLiteral("state"), m_repeatMode}};
  if (!m_activeDeviceId.isEmpty())
    query.insert(QStringLiteral("device_id"), m_activeDeviceId);
  const QString wanted = m_repeatMode;
  m_api->put(QStringLiteral("/me/player/repeat"), query, {},
             [this, previous, wanted](int status, const QJsonDocument &) {
               if ((status < 200 || status >= 300) && m_repeatWanted == wanted) {
                 // Antes, a falha era silenciosa e o próximo GET só desfazia o ícone.
                 m_repeatMode = m_repeatWanted = previous;
                 emit stateChanged();
                 emit message(status == 403
                     ? tr("O Spotify não permite mudar a repetição nesta faixa (reprodução automática).")
                     : tr("Não foi possível mudar a repetição (HTTP %1).").arg(status));
               }
               refreshSoon(800);
             });
}

// O librespot zera repetição e aleatório a cada nova seleção (tocar álbum,
// Shake, Descoberta 2+1). Reaplica a escolha do usuário logo depois da carga.
void Player::reapplyRepeat(const QString &deviceId) {
  if (m_repeatWanted == QLatin1String("off"))
    return;
  QVariantMap query{{QStringLiteral("state"), m_repeatWanted}};
  if (!deviceId.isEmpty())
    query.insert(QStringLiteral("device_id"), deviceId);
  m_repeatClock.restart();
  m_api->put(QStringLiteral("/me/player/repeat"), query, {},
             [this](int, const QJsonDocument &) { refreshSoon(800); });
}

// Pular faixa desliga a repetição de uma faixa no librespot, como no app
// oficial; a repetição da fila continua.
void Player::skipLeavesTrackRepeat() {
  if (m_repeatWanted != QLatin1String("track"))
    return;
  m_repeatMode = m_repeatWanted = QStringLiteral("context");
  m_repeatClock.restart();
  emit stateChanged();
}

void Player::setOrderedQueue(const QVariantList &rows) {
  m_orderedRows = rows.mid(0, 500);
  m_orderedQueueDevice = targetDeviceForPlay();
  m_deviceQueueKnown = !m_orderedRows.isEmpty();
  if (!m_restoredPending)
    scheduleMemorySave(600);
}

// Fila conhecida pelo próprio app (mix aplicado): mostra as próximas na hora,
// inclusive quando a faixa atual não muda e o Spotify ainda não atualizou.
bool Player::queueFromOrderedRows() {
  if (m_orderedRows.isEmpty() || m_orderedQueueDevice != targetDeviceForPlay())
    return false;
  int index = -1;
  for (int i = 0; i < m_orderedRows.size(); ++i)
    if (m_orderedRows[i].toMap().value(QStringLiteral("uri")).toString() == m_trackUri) {
      index = i;
      break;
    }
  // Logo após a carga a faixa ainda pode ser a anterior; quem invalida a fila
  // ordenada é uma seleção comum (selectionReplaced), não esta consulta.
  if (index < 0)
    return false;
  QVariantList upcoming;
  for (int i = index + 1; i < m_orderedRows.size(); ++i) {
    const QVariantMap row = m_orderedRows[i].toMap();
    QVariantMap item;
    item.insert(QStringLiteral("uri"), row.value(QStringLiteral("uri")));
    item.insert(QStringLiteral("name"), row.value(QStringLiteral("title"), row.value(QStringLiteral("name"))));
    item.insert(QStringLiteral("artists"), row.value(QStringLiteral("artist"), row.value(QStringLiteral("artists"))));
    item.insert(QStringLiteral("artistId"), row.value(QStringLiteral("artistId")));
    item.insert(QStringLiteral("artistCredits"), row.value(QStringLiteral("artistCredits")));
    item.insert(QStringLiteral("album"), row.value(QStringLiteral("album")));
    item.insert(QStringLiteral("albumId"), row.value(QStringLiteral("albumId")));
    item.insert(QStringLiteral("year"), row.value(QStringLiteral("year")));
    item.insert(QStringLiteral("coverUrl"), row.value(QStringLiteral("image"), row.value(QStringLiteral("coverUrl"))));
    item.insert(QStringLiteral("durationMs"), row.value(QStringLiteral("durationMs")));
    item.insert(QStringLiteral("mixExternal"), row.value(QStringLiteral("mixExternal")).toBool());
    item.insert(QStringLiteral("queueAdded"), row.value(QStringLiteral("queueAdded")).toLongLong());
    upcoming << item;
  }
  publishQueue(std::move(upcoming));
  emit queueRefreshFinished(200);
  return true;
}

QVariantList Player::knownQueueForJam() const {
  if (m_orderedQueueDevice == targetDeviceForPlay()) {
    for (qsizetype i = 0; i < m_orderedRows.size(); ++i)
      if (m_orderedRows[i].toMap().value("uri") == m_trackUri)
        return m_orderedRows.mid(i);
  }
  if (m_queuePartial || m_queueTrack != m_trackUri || m_queueDevice != targetDeviceForPlay())
    return {};
  return queueForEditing();
}

void Player::toggleLike() {
  if (localPlayback())
    return;
  if (!m_trackUri.startsWith(QLatin1String("spotify:track:")))
    return;
  const bool newState = !m_liked;
  m_liked = newState;
  emit likedChanged();
  const QVariantMap q{{QStringLiteral("uris"), m_trackUri}};
  auto done = [this, newState, uri=m_trackUri](int status, const QJsonDocument &) {
    if(uri!=m_trackUri)return;
    if (status < 200 || status >= 300) { // desfaz o otimismo
      m_liked = !newState;
      emit likedChanged();
      emit message(tr("Não consegui atualizar suas Músicas Curtidas."));
    } else {
      emit message(newState ? tr("Adicionada às Músicas Curtidas")
                            : tr("Removida das Músicas Curtidas"));
    }
  };
  if (newState)
    m_api->put(QStringLiteral("/me/library"), q, {}, done);
  else
    m_api->del(QStringLiteral("/me/library"), q, {}, done);
}

void Player::playContext(const QString &contextUri, const QString &offsetUri,
                         int offsetIndex, const QString &contextTitle) {
  emit playbackRequested();
  m_deviceQueueKnown = false;
  clearRestoredPending();
  cancelTransition();
  ++m_transportGeneration;
  if (localPlayback())
    m_audio->returnToSpotify();
  cancelResume();
  m_lastUris.clear();
  m_contextTitle = contextTitle;
  QJsonObject body{{QStringLiteral("context_uri"), contextUri}};
  if (!offsetUri.isEmpty())
    body.insert(QStringLiteral("offset"),
                QJsonObject{{QStringLiteral("uri"), offsetUri}});
  else if (offsetIndex >= 0)
    body.insert(QStringLiteral("offset"),
                QJsonObject{{QStringLiteral("position"), offsetIndex}});
  sendPlay(body, targetDeviceForPlay());
}

void Player::playUris(const QStringList &uris, int offsetIndex) {
  emit playbackRequested();
  m_deviceQueueKnown = false;
  clearRestoredPending();
  cancelTransition();
  ++m_transportGeneration;
  if (localPlayback())
    m_audio->returnToSpotify();
  cancelResume();
  if (uris.isEmpty())
    return;
  m_contextTitle.clear();
  // A API aceita no máximo algumas centenas de URIs; mandamos uma janela em
  // volta da faixa escolhida.
  const int start = qMax(0, offsetIndex - 50);
  const QStringList window = uris.mid(start, 300);
  m_lastUris = window;
  QJsonObject body{
      {QStringLiteral("uris"), QJsonArray::fromStringList(window)},
      {QStringLiteral("offset"),
       QJsonObject{{QStringLiteral("position"), offsetIndex - start}}},
  };
  sendPlay(body, targetDeviceForPlay());
}

void Player::playOrderedUris(const QStringList &uris) {
  if (uris.isEmpty())
    return;
  emit playbackRequested();
  clearRestoredPending();
  cancelTransition();
  cancelResume();
  if (localPlayback())
    m_audio->returnToSpotify();
  m_lastUris = uris.mid(0, 500);
  m_shuffle = false;
  emit stateChanged();
  scheduleMemorySave(400);
  const auto device = targetDeviceForPlay();
  if (!device.isEmpty() && device == m_localDeviceId && m_librespot->playQueue(m_lastUris)) {
    ++m_transportGeneration;
    m_transportIntentClock.restart();
    m_selectionClock.restart();
    cancelSeek();
    m_queueEditPending = false;
    m_queueEditInFlight = 0;
    QTimer::singleShot(650, this, [this, device, generation=m_transportGeneration]{
      if (generation != m_transportGeneration) return;
      reapplyRepeat(device);
      refresh();
    });
    return;
  }
  sendPlay({{"uris", QJsonArray::fromStringList(m_lastUris)},
            {"position_ms", 0}, {"offset", QJsonObject{{"position", 0}}}},
           device, false, true);
}

void Player::playSavedQueue(const QVariantList &tracks, int index) {
  emit selectionReplaced();
  QVariantList rows;
  QStringList uris;
  for (qsizetype i = index; i < tracks.size() && rows.size() < 500; ++i) {
    const auto row = tracks[i].toMap();
    const auto uri = row.value("uri").toString();
    if (!uri.startsWith("spotify:track:"))
      continue;
    rows << row;
    uris << uri;
  }
  if (rows.isEmpty())
    return;
  setOrderedQueue(rows);
  playOrderedUris(uris);
}

bool Player::applyQueueEdit(const QVariantList &rows) {
  if (!queueEditingAvailable()) {
    emit message(tr("A edição da fila requer o motor local do Tonalify."));
    return false;
  }
  if (m_queuePartial && m_queueTrack == m_trackUri) {
    emit message(tr("A fila disponível é parcial. A ordem atual foi preservada."));
    return false;
  }
  return commitQueueEdit(rows);
}

void Player::addToQueue(const QString &uri) {
  m_api->post(
      QStringLiteral("/me/player/queue"), {{QStringLiteral("uri"), uri}}, {},
      [this](int status, const QJsonDocument &) {
        emit message(status < 300 ? tr("Adicionada à fila")
                                  : tr("Não consegui adicionar à fila"));
        refreshQueue();
      });
}

void Player::publishQueue(QVariantList rows, bool partial) {
  const auto device = targetDeviceForPlay();
  const bool sameKnown = m_deviceQueueKnown && m_queueTrack == m_trackUri && !m_queue.isEmpty();
  if (partial && sameKnown &&
      !tonal::playback::spotifyWindowBlocksEditing(true, partial)) {
    rows = m_queue;
    partial = false;
  }
  if (partial && !m_shuffle && m_queueTrack == m_trackUri && m_queueDevice == device &&
      !m_contextUri.isEmpty() && m_queueContext == m_contextUri && rows.size() >= 2 &&
      rows.size() < m_queue.size()) {
    const bool matching = std::equal(rows.cbegin(), rows.cend(), m_queue.cbegin(),
      [](const QVariant &left, const QVariant &right) {
        return left.toMap().value("uri") == right.toMap().value("uri");
      });
    if (matching)
      rows = m_queue;
  }
  if (rows == m_queue && m_queueTrack == m_trackUri && m_queueDevice == device &&
      m_queueContext == m_contextUri && m_queuePartial == partial)
    return;
  m_queue = std::move(rows);
  m_queuePartial = partial;
  m_queueTrack = m_trackUri;
  m_queueContext = m_contextUri;
  m_queueDevice = device;
  ++m_queueRevision;
  emit queueChanged();
  if (!m_restoredPending)
    scheduleMemorySave(800);
}

bool Player::queueEditingAvailable() const {
  return !localPlayback() && playingHere() && m_librespot->queueEditingAvailable();
}

QString Player::queueEditToken() const {
  if (m_restoredPending && m_restoredSnapshot.mode == "spotify" &&
      m_trackUri.startsWith(QLatin1String("spotify:track:")) &&
      m_queueTrack == m_trackUri && !m_queuePartial && m_queue.size() < 500) {
    return QString::number(m_queueRevision);
  }
  if (m_queuePartial || !queueEditingAvailable() || !m_trackUri.startsWith("spotify:track:") ||
      m_queueTrack != m_trackUri || m_queueDevice.isEmpty() ||
      m_queueDevice != targetDeviceForPlay() || m_queue.size() >= 500 || m_queueCapacityExceeded)
    return {};
  return QString::number(m_queueRevision);
}

QVariantList Player::queueForEditing() const {
  for (int i = 0; i < m_orderedRows.size(); ++i)
    if (m_orderedQueueDevice == targetDeviceForPlay() && m_orderedRows[i].toMap().value("uri") == m_trackUri)
      return m_orderedRows.mid(i);

  QVariantList rows{QVariantMap{{"provider","Spotify"},{"id",m_trackUri},{"uri",m_trackUri},
    {"title",m_trackName},{"artist",artistsText()},{"artistCredits",m_artists},
    {"album",m_albumName},{"albumId",m_albumUri.section(':',-1)},{"image",m_coverUrl},{"durationMs",m_durationMs}}};
  for (const auto &entry : m_queue) {
    auto row = entry.toMap();
    row["provider"] = "Spotify";
    row["id"] = row.value("uri");
    row["title"] = row.value("name");
    row["artist"] = row.value("artists");
    row["image"] = row.value("coverUrl");
    rows << row;
  }
  return rows;
}

bool Player::editQueue(const QString &token, const QVariantList &order) {
  if (token.isEmpty() || token != queueEditToken()) {
    emit message(tr("A fila ou o dispositivo mudou. Tente novamente."));
    return false;
  }
  if (m_restoredPending && m_restoredSnapshot.mode == "spotify") {
    const int base = m_restoredSnapshot.queueIndex;
    const int upcomingCount = int(m_restoredSnapshot.queue.size()) - base - 1;
    if (base < 0 || upcomingCount < 0)
      return false;
    std::vector<tonal::playback::MemoryTrack> updated;
    updated.reserve(std::size_t(base + 1 + order.size()));
    for (int i = 0; i <= base && i < int(m_restoredSnapshot.queue.size()); ++i)
      updated.push_back(m_restoredSnapshot.queue[std::size_t(i)]);
    QSet<int> used;
    for (const auto &entry : order) {
      bool ok = false;
      const int idx = entry.toInt(&ok);
      if (!ok || idx < 0 || idx >= upcomingCount || used.contains(idx))
        return false;
      used.insert(idx);
      updated.push_back(m_restoredSnapshot.queue[std::size_t(base + 1 + idx)]);
    }
    m_restoredSnapshot.queue = std::move(updated);
    m_restoredSnapshot.queueOrdered = true;
    applyRestoredSnapshotToUi(m_restoredSnapshot);
    savePlaybackMemoryNow();
    return true;
  }
  const auto current = queueForEditing();
  QVariantList rows{current.first()};
  QSet<int> used;
  for (const auto &entry : order) {
    bool ok = false;
    const int index = entry.toInt(&ok);
    if (!ok || index < 0 || index >= current.size() - 1 || used.contains(index))
      return false;
    used.insert(index);
    rows << current.at(index + 1);
  }
  return commitQueueEdit(rows);
}

bool Player::playQueueEntry(const QString &token, int index) {
  if (token.isEmpty() || token != queueEditToken() || index < -1 || index >= m_queue.size())
    return false;
  if (m_restoredPending && m_restoredSnapshot.mode == "spotify") {
    const int base = m_restoredSnapshot.queueIndex;
    if (base < 0 || base >= int(m_restoredSnapshot.queue.size()))
      return false;
    if (index >= 0) {
      const int target = base + 1 + index;
      if (target >= int(m_restoredSnapshot.queue.size()))
        return false;
      auto selected = m_restoredSnapshot.queue[std::size_t(target)];
      m_restoredSnapshot.queue.erase(m_restoredSnapshot.queue.begin() + target);
      m_restoredSnapshot.queue[std::size_t(base)] = selected;
      m_restoredSnapshot.current = selected;
      m_restoredSnapshot.queueOrdered = true;
      skipLeavesTrackRepeat();
      m_restoredSnapshot.repeatMode = m_repeatWanted.toStdString();
    }
    m_restoredSnapshot.positionMs = 0;
    applyRestoredSnapshotToUi(m_restoredSnapshot);
    savePlaybackMemoryNow();
    resumeRestoredPlayback();
    return true;
  }
  auto rows = queueForEditing();
  const auto uriAtIndex = index == -1 ? QVariant(m_trackUri) : m_queue[index].toMap().value("uri");
  if (rows.size() != m_queue.size() + 1 || rows.at(index + 1).toMap().value("uri") != uriAtIndex)
    return false;
  if (index >= 0) {
    const auto selected = rows.takeAt(index + 1);
    rows[0] = selected;
  }
  QStringList uris;
  for (const auto &row : rows) {
    const auto uri = row.toMap().value("uri").toString();
    if (!uri.startsWith("spotify:track:"))
      return false;
    uris << uri;
  }
  if (index >= 0)
    skipLeavesTrackRepeat();
  setOrderedQueue(rows);
  ++m_queueRevision;
  m_queueTrack.clear();
  emit queueChanged();
  emit orderedQueueEdited(rows);
  playOrderedUris(uris);
  if (uris.first() == m_trackUri)
    queueFromOrderedRows();
  return true;
}

bool Player::commitQueueEdit(const QVariantList &rows) {
  static const QRegularExpression valid("^spotify:track:[A-Za-z0-9]{22}$");
  if (!queueEditingAvailable() || m_queueCapacityExceeded || rows.isEmpty() || rows.size() > tonal::playback::kQueueMaxEntries || rows.first().toMap().value("uri") != m_trackUri)
    return false;
  for (const auto &row : rows) {
    if (!valid.match(row.toMap().value("uri").toString()).hasMatch()) {
      emit message(tr("A fila contém itens incompatíveis com esta edição."));
      return false;
    }
  }
  setOrderedQueue(rows);
  m_queueEditAnchor = m_trackUri;
  m_queueEditDevice = targetDeviceForPlay();
  m_queueEditPending = true;
  emit orderedQueueEdited(rows);
  queueFromOrderedRows();
  dispatchQueueEdit();
  return queueEditPending();
}

void Player::setQueueCapacityExceeded(bool exceeded) {
  if (m_queueCapacityExceeded == exceeded)
    return;
  m_queueCapacityExceeded = exceeded;
  ++m_queueRevision;
  emit queueChanged();
}

void Player::dispatchQueueEdit() {
  if (!m_queueEditPending || m_queueEditInFlight != 0)
    return;
  m_queueEditPending = false;
  if (!queueEditingAvailable() || m_trackUri != m_queueEditAnchor ||
      targetDeviceForPlay() != m_queueEditDevice)
    return;
  m_sentQueueUris.clear();
  for (const auto &row : m_orderedRows)
    m_sentQueueUris << row.toMap().value("uri").toString();
  m_sentQueueDevice = m_queueEditDevice;
  const auto serial = ++m_queueEditSerial;
  m_queueEditInFlight = serial;
  if (!m_librespot->writeQueueEdit(serial, m_sentQueueUris)) {
    finishQueueEdit(serial, false);
    return;
  }
  QTimer::singleShot(4000, this, [this, serial] { finishQueueEdit(serial, false); });
}

void Player::finishQueueEdit(quint64 serial, bool accepted) {
  if (serial != m_queueEditInFlight)
    return;
  m_queueEditInFlight = 0;
  if (accepted && m_sentQueueDevice == targetDeviceForPlay()) {
    m_lastUris = m_sentQueueUris;
    m_shuffle = false;
    emit stateChanged();
    scheduleMemorySave(300);
  } else if (!m_queueEditPending && m_sentQueueDevice == targetDeviceForPlay()) {
    m_orderedRows.clear();
    emit selectionReplaced();
    m_queueTrack.clear();
    emit queueChanged();
    emit message(tr("O motor não confirmou a edição da fila. Tente novamente."));
    refreshQueue();
  }
  dispatchQueueEdit();
}

namespace {
// queueAdded > 0: "Adicionar à fila" (ordem de inclusão); < 0: "Colocar como
// próxima"; 0: faixa comum. A próxima escolhida entra logo após a atual e o
// bloco de próximas contíguo fica sempre à frente das adições.
qsizetype leadingNextEnd(const QVariantList &rows) {
  qsizetype end = 1;
  while (end < rows.size() && rows[end].toMap().value("queueAdded").toLongLong() < 0)
    ++end;
  return end;
}
qsizetype queueInsertionIndex(const QVariantList &rows, int placement) {
  if (placement == 0)
    return rows.size();
  if (placement == 1)
    return qMin<qsizetype>(1, rows.size());
  qsizetype at = leadingNextEnd(rows);
  qint64 lastAdded = 0;
  for (qsizetype i = 1; i < rows.size(); ++i) {
    const auto sequence = rows[i].toMap().value("queueAdded").toLongLong();
    if (sequence > lastAdded) {
      lastAdded = sequence;
      at = qMax(at, i + 1);
    }
  }
  return qMin(at, rows.size());
}
qint64 queueInsertionMarker(const QVariantList &rows, int placement) {
  if (placement == 1)
    return -1;
  if (placement == 0)
    return 0;
  qint64 lastAdded = 0;
  for (qsizetype i = 1; i < rows.size(); ++i)
    lastAdded = qMax(lastAdded, rows[i].toMap().value("queueAdded").toLongLong());
  return lastAdded + 1;
}
} // namespace

int Player::queueMaxEntries() const { return tonal::playback::kQueueMaxEntries; }

void Player::insertInQueue(const QVariantMap &track, int placement) {
  insertTracksInQueue({track}, placement);
}

void Player::insertTracksInQueue(const QVariantList &tracks, int placement) {
  insertTracksInQueueFrom(tracks, placement, int(tracks.size()));
}

// 0.20.0: teto único da fila (tonal::playback::kQueueMaxEntries, compartilhado com o Android).
// Entra só o que cabe e o aviso diz quantas entraram. sourceTotal > tracks.size() quando a origem
// (playlist/álbum) tinha mais músicas do que as carregadas, cortadas no próprio teto.
void Player::insertTracksInQueueFrom(const QVariantList &tracks, int placement, int sourceTotal) {
  using tonal::playback::kQueueMaxEntries;
  static const QRegularExpression valid("^spotify:track:[A-Za-z0-9]{22}$");
  if (m_restoredPending && m_restoredSnapshot.mode == "spotify" && placement >= 0 && placement <= 2) {
    QVariantList accepted;
    for (const auto &value : tracks) {
      const auto track = value.toMap();
      if (valid.match(track.value("uri").toString()).hasMatch())
        accepted << track;
    }
    if (accepted.isEmpty()) {
      emit message(tr("Inicie uma seleção no Tonalify antes de editar a fila."));
      return;
    }
    const int requested = int(accepted.size()) + qMax(0, sourceTotal - int(tracks.size()));
    const int base = qBound(0, m_restoredSnapshot.queueIndex, int(m_restoredSnapshot.queue.size()) - 1);
    QVariantList rows;
    for (int i = base; i < int(m_restoredSnapshot.queue.size()); ++i)
      rows << PlaybackMemoryStore::trackToOrderedRow(m_restoredSnapshot.queue[std::size_t(i)]);
    const auto initialSize = rows.size();
    const int fits = tonal::playback::fitQueue(int(rows.size()), int(accepted.size())).accepted;
    for (int i = 0; i < fits && rows.size() < kQueueMaxEntries; ++i) {
      const auto track = accepted[i].toMap();
      const auto json = QJsonObject::fromVariantMap(track);
      auto row = json.value("album").isObject() ? simplifyItem(json) : track;
      if (json.value("artists").isArray()) {
        row["artistCredits"] = json.value("artists").toArray().toVariantList();
        row["artistId"] = json.value("artists").toArray().at(0).toObject().value("id").toString();
        row["artist"] = joinArtists(json.value("artists").toArray());
      } else if (!row.contains("artist")) {
        row["artist"] = row.value("artists");
      }
      row["provider"] = "Spotify";
      row["id"] = row.value("uri");
      if (!row.contains("title")) row["title"] = row.value("name");
      if (!row.contains("image")) row["image"] = row.value("coverUrl");
      const auto at = queueInsertionIndex(rows, placement);
      row["queueAdded"] = queueInsertionMarker(rows, placement);
      rows.insert(at, row);
    }
    const int inserted = int(rows.size() - initialSize);
    if (inserted > 0) {
      std::vector<tonal::playback::MemoryTrack> updated;
      updated.reserve(std::size_t(base + rows.size()));
      for (int i = 0; i < base; ++i)
        updated.push_back(m_restoredSnapshot.queue[std::size_t(i)]);
      for (const auto &r : rows)
        updated.push_back(PlaybackMemoryStore::trackFromVariant(r.toMap(), "spotify"));
      m_restoredSnapshot.queue = std::move(updated);
      m_restoredSnapshot.queueOrdered = true;
      applyRestoredSnapshotToUi(m_restoredSnapshot);
      savePlaybackMemoryNow();
    }
    if (inserted < requested)
      emit message(QString::fromStdString(tonal::playback::queueLimitMessage(inserted, requested)));
    else if (inserted > 0)
      emit message(QString::fromStdString(tonal::playback::queueAddedMessage(inserted)));
    return;
  }
  if (!queueEditingAvailable()) {
    emit message(tr("A edição da fila requer o motor local do Tonalify."));
    return;
  }
  QVariantList accepted;
  for (const auto &value : tracks) {
    const auto track = value.toMap();
    if (valid.match(track.value("uri").toString()).hasMatch())
      accepted << track;
  }
  if (localPlayback() || m_trackUri.isEmpty() || targetDeviceForPlay().isEmpty() ||
      accepted.isEmpty() || placement < 0 || placement > 2) {
    emit message(tr("Inicie uma seleção no Tonalify antes de editar a fila."));
    return;
  }
  if (m_queueCapacityExceeded) {
    emit message(tr("A fila do Jam excede 500 músicas. Aguarde espaço para editar."));
    return;
  }
  const int requested = int(accepted.size()) + qMax(0, sourceTotal - int(tracks.size()));
  if (m_queueInsertions.size() >= kQueueMaxEntries) {
    emit message(QString::fromStdString(tonal::playback::queueLimitMessage(0, requested)));
    return;
  }
  const bool start = m_queueInsertions.isEmpty();
  m_queueRequested += requested;
  for (const auto &value : accepted) {
    if (m_queueInsertions.size() >= kQueueMaxEntries)
      break;
    m_queueInsertions.append({value.toMap(), placement});
  }
  if (!start)
    return;
  const auto anchor = m_trackUri, device = targetDeviceForPlay();
  auto link = std::make_shared<QMetaObject::Connection>();
  *link = connect(this, &Player::queueRefreshFinished, this, [this,link,anchor,device](int status) {
    disconnect(*link);
    const auto insertions = std::exchange(m_queueInsertions, {});
    const int requestedAll = qMax(std::exchange(m_queueRequested, 0), int(insertions.size()));
    if (status != 200 || anchor != m_trackUri || device != targetDeviceForPlay() || localPlayback()) {
      emit message(tr("Não foi possível carregar a fila desta música. Tente novamente."));
      return;
    }
    if (m_queuePartial) {
      emit message(tr("A fila disponível é parcial. A ordem atual foi preservada."));
      return;
    }
    auto rows = queueForEditing();
    const auto initialSize = rows.size();
    const int fits = tonal::playback::fitQueue(int(rows.size()), int(insertions.size())).accepted;
    for (const auto &[track, placement] : insertions) {
      if (rows.size() - initialSize >= fits || rows.size() >= kQueueMaxEntries)
        break;
      const auto json = QJsonObject::fromVariantMap(track);
      auto row = json.value("album").isObject() ? simplifyItem(json) : track;
      if (json.value("artists").isArray()) {
        row["artistCredits"] = json.value("artists").toArray().toVariantList();
        row["artistId"] = json.value("artists").toArray().at(0).toObject().value("id").toString();
        row["artist"] = joinArtists(json.value("artists").toArray());
      } else if (!row.contains("artist")) {
        row["artist"] = row.value("artists");
      }
      row["provider"] = "Spotify";
      row["id"] = row.value("uri");
      if (!row.contains("title")) row["title"] = row.value("name");
      if (!row.contains("image")) row["image"] = row.value("coverUrl");
      const auto at = queueInsertionIndex(rows, placement);
      row["queueAdded"] = queueInsertionMarker(rows, placement);
      rows.insert(at, row);
    }
    const auto inserted = int(rows.size() - initialSize);
    // commitQueueEdit só devolve true se a edição ficou pendente (outra em voo); a recusa do motor
    // chega depois por finishQueueEdit, com a própria mensagem.
    if (inserted > 0)
      commitQueueEdit(rows);
    if (inserted < requestedAll)
      emit message(QString::fromStdString(tonal::playback::queueLimitMessage(inserted, requestedAll)));
    else if (inserted > 0)
      emit message(QString::fromStdString(tonal::playback::queueAddedMessage(inserted)));
  });
  QTimer::singleShot(10000, this, [this,link] {
    if (disconnect(*link)) {
      m_queueInsertions.clear();
      m_queueRequested = 0;
      emit message(tr("Não foi possível carregar a fila a tempo."));
    }
  });
  refreshQueue();
}


void Player::transferTo(const QString &deviceId) {
  clearRestoredPending();
  cancelTransition();
  if (localPlayback())
    m_audio->returnToSpotify();
  cancelResume();
  if (deviceId.isEmpty())
    return;
  ++m_transportGeneration;
  m_transportIntentClock.restart();
  const QJsonObject body{
      {QStringLiteral("device_ids"), QJsonArray{deviceId}},
      {QStringLiteral("play"), true},
  };
  m_api->put(QStringLiteral("/me/player"), {}, QJsonDocument(body),
             [this](int status, const QJsonDocument &) {
               if (status >= 300)
                 emit message(tr("Não consegui trocar de dispositivo."));
               refreshSoon(700);
               QTimer::singleShot(1500, this, &Player::refreshDevices);
             });
}

// ---------------------------------------------------------------- memória de reprodução

void Player::setMemoryFile(const QString &path) {
  m_memory.setFilePath(path);
}

void Player::clearRestoredPending() {
  const bool changed = m_restoredPending;
  m_restoredPending = false;
  m_deferredRestorePlay = false;
  m_restoredSnapshot = {};
  m_unconfirmed.reset();
  if (changed)
    emit stateChanged();
}

void Player::clearPlaybackMemory() {
  m_memorySaveTimer.stop();
  clearRestoredPending();
  m_memory.clearState();
}

void Player::scheduleMemorySave(int delayMs) {
  if (m_memory.filePath().isEmpty())
    return;
  if (delayMs <= 0) {
    m_memorySaveTimer.stop();
    savePlaybackMemoryNow();
    return;
  }
  if (!m_memorySaveTimer.isActive() || m_memorySaveTimer.remainingTime() > delayMs)
    m_memorySaveTimer.start(delayMs);
}

tonal::playback::PlaybackSnapshot Player::buildMemorySnapshot(tonal::playback::QueueOrigin *origin) const {
  if (origin)
    *origin = tonal::playback::QueueOrigin::Known;
  if (m_unconfirmed && m_unconfirmed->valid()) {
    // O relógio da tela já anda, mas nada tocou ainda: vale a posição pedida.
    auto snap = *m_unconfirmed;
    snap.savedAtMs = QDateTime::currentMSecsSinceEpoch();
    return snap;
  }
  if (m_restoredPending && m_restoredSnapshot.valid()) {
    auto snap = m_restoredSnapshot;
    snap.savedAtMs = QDateTime::currentMSecsSinceEpoch();
    snap.positionMs = positionMs();
    snap.repeatMode = m_repeatWanted.toStdString();
    snap.shuffle = m_shuffle;
    return tonal::playback::sanitizePlaybackMemory(snap);
  }
  tonal::playback::PlaybackSnapshot snap;
  snap.app = "tonalify";
  snap.savedAtMs = QDateTime::currentMSecsSinceEpoch();
  if (localPlayback()) {
    const QString path = m_audio->localFileUrl().toLocalFile();
    if (path.isEmpty() || !QFileInfo::exists(path))
      return {};
    snap.mode = "local";
    snap.contextType = "local";
    snap.contextTitle = m_audio->localName().toStdString();
    snap.positionMs = m_audio->positionMs();
    snap.queueIndex = 0;
    snap.queueOrdered = true;
    snap.current.provider = "Local";
    snap.current.id = path.toStdString();
    snap.current.title = m_audio->localName().toStdString();
    snap.current.localFile = path.toStdString();
    snap.current.durationMs = m_audio->durationMs();
    snap.queue.push_back(snap.current);
    return tonal::playback::sanitizePlaybackMemory(snap);
  }
  if (m_trackUri.isEmpty())
    return {};

  snap.mode = "spotify";
  snap.contextUri = m_contextUri.toStdString();
  snap.contextTitle = m_contextTitle.toStdString();
  snap.positionMs = displayPositionMs();
  snap.shuffle = m_shuffle;
  snap.repeatMode = m_repeatWanted.toStdString();
  snap.mixRandom = m_listeningMix && m_listeningMix->randomEnabled();
  snap.mixDiscovery = m_listeningMix && m_listeningMix->discoveryEnabled();

  QVariantMap currentMap;
  currentMap.insert(QStringLiteral("provider"), QStringLiteral("Spotify"));
  currentMap.insert(QStringLiteral("uri"), m_trackUri);
  currentMap.insert(QStringLiteral("id"), m_trackUri);
  currentMap.insert(QStringLiteral("title"), m_trackName);
  currentMap.insert(QStringLiteral("artist"), artistsText());
  currentMap.insert(QStringLiteral("artistCredits"), m_artists);
  currentMap.insert(QStringLiteral("album"), m_albumName);
  currentMap.insert(QStringLiteral("albumId"), m_albumUri.section(QLatin1Char(':'), -1));
  currentMap.insert(QStringLiteral("albumUri"), m_albumUri);
  currentMap.insert(QStringLiteral("coverUrl"), m_coverUrl);
  currentMap.insert(QStringLiteral("coverUrlLarge"), m_coverUrlLarge);
  currentMap.insert(QStringLiteral("durationMs"), m_durationMs);
  snap.current = PlaybackMemoryStore::trackFromVariant(currentMap, "spotify");

  const auto rowsOf = [](const QVariantList &rows) {
    std::vector<tonal::playback::MemoryTrack> out;
    out.reserve(std::size_t(rows.size()));
    for (const QVariant &row : rows)
      out.push_back(PlaybackMemoryStore::trackFromVariant(row.toMap(), "spotify"));
    return out;
  };
  auto ordered = rowsOf(m_orderedRows);
  // A lista ordenada traz também as anteriores: procura perto de onde a fila mostrada está.
  const int cursor = std::max(0, int(m_orderedRows.size()) - int(m_queue.size()) - 1);
  const int inOrdered = tonal::playback::nearestOccurrence(ordered, cursor, snap.current, "spotify");
  auto upcoming = rowsOf(m_queue);
  // Entre a troca de faixa e a consulta da fila, a atual ainda aparece como próxima.
  const int inUpcoming = m_queueTrack == m_trackUri
      ? -1 : tonal::playback::nearestOccurrence(upcoming, 0, snap.current, "spotify");
  if (inOrdered >= 0) {
    snap.queueOrdered = true;
    snap.queue = std::move(ordered);
    snap.queueIndex = inOrdered;
  } else if (!upcoming.empty() && (m_queueTrack == m_trackUri || inUpcoming >= 0)) {
    snap.queueOrdered = m_contextUri.isEmpty();
    snap.queue = std::move(upcoming);
    if (inUpcoming < 0)
      snap.queue.insert(snap.queue.begin(), snap.current);
    snap.queueIndex = std::max(0, inUpcoming);
  } else if (!m_lastUris.isEmpty() && m_lastUris.contains(m_trackUri)) {
    snap.queueOrdered = m_contextUri.isEmpty();
    const int idx = int(m_lastUris.indexOf(m_trackUri));
    for (int i = 0; i < m_lastUris.size(); ++i) {
      if (i == idx) {
        snap.queue.push_back(snap.current);
      } else {
        tonal::playback::MemoryTrack stub;
        stub.provider = "Spotify";
        stub.uri = m_lastUris[i].toStdString();
        stub.id = stub.uri;
        snap.queue.push_back(std::move(stub));
      }
    }
    snap.queueIndex = idx;
  } else {
    snap.queueOrdered = m_contextUri.isEmpty();
    snap.queue.push_back(snap.current);
    snap.queueIndex = 0;
    if (origin)
      *origin = tonal::playback::QueueOrigin::Unknown;
  }
  return tonal::playback::sanitizePlaybackMemory(snap);
}

void Player::savePlaybackMemoryNow() {
  if (m_memory.filePath().isEmpty())
    return;
  auto origin = tonal::playback::QueueOrigin::Known;
  auto snap = buildMemorySnapshot(&origin);
  if (!snap.valid())
    return;
  if (origin != tonal::playback::QueueOrigin::Known)
    snap = tonal::playback::mergePlaybackMemory(m_memory.loadSnapshot(), snap, origin);
  m_memory.saveSnapshot(snap);
}

void Player::applyRestoredSnapshotToUi(const tonal::playback::PlaybackSnapshot &snap) {
  auto qstr = [](const std::string &s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); };
  m_isPlaying = false;
  m_tickTimer.stop();
  m_activeDeviceId.clear();
  m_activeDeviceName.clear();

  if (snap.mode == "local") {
    m_trackUri = QStringLiteral("local:audio");
    m_trackName = qstr(snap.current.title);
    m_artists.clear();
    m_albumName = QStringLiteral("Arquivo local");
    m_albumUri.clear();
    m_coverUrl.clear();
    m_coverUrlLarge.clear();
    m_durationMs = snap.current.durationMs;
    m_contextUri.clear();
    m_contextTitle = qstr(snap.contextTitle);
    m_shuffle = false;
    m_repeatMode = m_repeatWanted = QStringLiteral("off");
    m_queue.clear();
    m_orderedRows.clear();
    m_lastUris.clear();
    m_queueTrack.clear();
    m_queueContext.clear();
    m_queuePartial = false;
    m_deviceQueueKnown = false;
    ++m_queueRevision;
    setPositionBase(snap.positionMs);
    emit trackChanged();
    emit stateChanged();
    emit queueChanged();
    return;
  }

  m_trackUri = qstr(snap.current.uri);
  m_trackName = qstr(snap.current.title);
  m_artists.clear();
  for (const auto &c : snap.current.artistCredits) {
    QVariantMap am;
    am.insert(QStringLiteral("name"), qstr(c.name));
    if (!c.id.empty())
      am.insert(QStringLiteral("id"), qstr(c.id));
    if (!c.uri.empty())
      am.insert(QStringLiteral("uri"), qstr(c.uri));
    m_artists << am;
  }
  if (m_artists.isEmpty() && !snap.current.artist.empty()) {
    m_artists << QVariantMap{{QStringLiteral("name"), qstr(snap.current.artist)}};
  }
  m_albumName = qstr(snap.current.album);
  m_albumUri = qstr(snap.current.albumUri);
  if (m_albumUri.isEmpty() && !snap.current.albumId.empty())
    m_albumUri = QStringLiteral("spotify:album:") + qstr(snap.current.albumId);
  m_coverUrl = qstr(snap.current.coverUrl);
  m_coverUrlLarge = qstr(snap.current.coverUrlLarge.empty() ? snap.current.coverUrl : snap.current.coverUrlLarge);
  m_durationMs = snap.current.durationMs;
  m_contextUri = qstr(snap.contextUri);
  m_contextTitle = qstr(snap.contextTitle);
  m_shuffle = snap.shuffle;
  m_repeatMode = m_repeatWanted = qstr(snap.repeatMode);

  QVariantList upcoming;
  QVariantList ordered;
  QStringList uris;
  for (std::size_t i = 0; i < snap.queue.size(); ++i) {
    const auto &item = snap.queue[i];
    if (int(i) > snap.queueIndex)
      upcoming << PlaybackMemoryStore::trackToVariant(item, true);
    ordered << PlaybackMemoryStore::trackToOrderedRow(item);
    uris << qstr(item.uri);
  }
  m_queue = std::move(upcoming);
  m_queueTrack = m_trackUri;
  m_queueContext = m_contextUri;
  m_queueDevice = targetDeviceForPlay();
  m_queuePartial = false;
  m_deviceQueueKnown = !snap.queue.empty();
  ++m_queueRevision;

  if (snap.queueOrdered) {
    m_orderedRows = ordered;
    m_orderedQueueDevice = targetDeviceForPlay();
    m_lastUris = uris;
    if (m_listeningMix) {
      m_listeningMix->restoreAppliedQueue(ordered.mid(snap.queueIndex), snap.mixRandom, snap.mixDiscovery);
    }
  } else {
    m_orderedRows.clear();
    m_orderedQueueDevice.clear();
    m_lastUris = uris;
  }

  setPositionBase(snap.positionMs);
  emit trackChanged();
  emit stateChanged();
  emit queueChanged();
}

bool Player::loadPlaybackMemory() {
  const auto loaded = m_memory.loadSnapshot();
  if (!loaded || !loaded->valid() || loaded->app != "tonalify")
    return false;
  if (loaded->mode == "spotify") {
    if (!m_auth->isAuthenticated())
      return false;
    m_restoredSnapshot = *loaded;
    m_restoredPending = true;
    m_deferredRestorePlay = false;
    applyRestoredSnapshotToUi(m_restoredSnapshot);
    noteResume(tonal::diagnostics::Level::Info, QStringLiteral("Memória lida: posição %1 s, música %2 de %3")
                                                    .arg(loaded->positionMs / 1000).arg(loaded->queueIndex + 1).arg(loaded->queue.size()));
    checkLiked();
    return true;
  }
  if (loaded->mode == "local") {
    const QString path = QString::fromUtf8(loaded->current.localFile.data(),
                                           qsizetype(loaded->current.localFile.size()));
    const QUrl url(path);
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : path;
    if (!QFileInfo::exists(localPath)) {
      m_memory.clearState();
      return false;
    }
    m_restoredSnapshot = *loaded;
    m_restoredPending = true;
    m_deferredRestorePlay = false;
    applyRestoredSnapshotToUi(m_restoredSnapshot);
    return true;
  }
  return false;
}

void Player::resumeRestoredPlayback() {
  if (!m_restoredPending)
    return;
  const auto snap = m_restoredSnapshot;
  const auto plan = tonal::playback::buildResumePlan(snap);
  if (plan.kind == tonal::playback::ResumePlan::Kind::None) {
    clearRestoredPending();
    return;
  }
  auto qstr = [](const std::string &s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); };

  if (plan.kind == tonal::playback::ResumePlan::Kind::LocalFile) {
    const QString path = qstr(plan.localFile);
    const QUrl url = path.startsWith(QLatin1String("file:")) ? QUrl(path) : QUrl::fromLocalFile(path);
    clearRestoredPending();
    if (!m_audio || !QFileInfo::exists(url.toLocalFile())) {
      emit message(tr("O arquivo salvo anteriormente não foi encontrado."));
      return;
    }
    m_audio->openFileAt(url, plan.positionMs);
    return;
  }

  if (!m_auth->isAuthenticated()) {
    emit message(tr("Entre com sua conta Spotify para continuar."));
    return;
  }

  const bool localTarget = m_activeDeviceId.isEmpty() || playingHere();
  const QString repeat = qstr(plan.repeatMode);

  if (localTarget && m_librespot->queueResumeAvailable()) {
    clearRestoredPending();
    cancelTransition();
    cancelResume();
    cancelSeek();
    m_queueEditPending = false;
    m_queueEditInFlight = 0;

    bool sent = false;
    if (plan.kind == tonal::playback::ResumePlan::Kind::Context) {
      sent = m_librespot->playContextAt(qstr(plan.contextUri), qstr(plan.trackUri),
                                        plan.offsetIndex, plan.useOffsetIndex,
                                        plan.positionMs, plan.shuffle, repeat);
    } else {
      QStringList uris;
      uris.reserve(qsizetype(plan.uris.size()));
      for (const auto &u : plan.uris)
        uris << qstr(u);
      m_lastUris = uris;
      m_orderedQueueDevice = targetDeviceForPlay();
      m_shuffle = false;
      sent = m_librespot->playQueueAt(uris, plan.offsetIndex, plan.positionMs, repeat);
    }
    if (sent) {
      trackResume(snap);
      ++m_transportGeneration;
      m_transportIntentClock.restart();
      m_selectionClock.restart();
      m_isPlaying = true;
      setPositionBase(plan.positionMs);
      m_tickTimer.start();
      if (m_audio)
        m_audio->setSpotifyPaused(false);
      m_librespot->setPlaybackExpected(true);
      emit stateChanged();
      refreshSoon(700);
      return;
    }
    // Se falhou o envio direto, volta a restaurar abaixo pela Web API.
    m_restoredSnapshot = snap;
    m_restoredPending = true;
  }

  if (localTarget &&
      (m_librespot->state() == LibrespotProcess::Starting ||
       m_librespot->state() == LibrespotProcess::Crashed ||
       m_librespot->state() == LibrespotProcess::Stopped ||
       (m_librespot->state() == LibrespotProcess::Ready && m_localDeviceId.isEmpty()))) {
    m_deferredRestorePlay = true;
    if (m_librespot->state() == LibrespotProcess::Crashed)
      m_librespot->restart();
    else if (m_librespot->state() == LibrespotProcess::Stopped)
      m_librespot->start();
    else if (m_librespot->state() == LibrespotProcess::Ready && m_localDeviceId.isEmpty())
      findLocalDevice(8);
    emit message(tr("Conectando o áudio; retomando de onde parou…"));
    return;
  }

  // Fallback Web API (dispositivo remoto ou librespot sem suporte a resume-v3).
  clearRestoredPending();
  cancelTransition();
  cancelResume();
  const QString device = targetDeviceForPlay();
  QJsonObject body{{QStringLiteral("position_ms"), plan.positionMs}};
  bool ordered = false;
  if (plan.kind == tonal::playback::ResumePlan::Kind::Context) {
    body.insert(QStringLiteral("context_uri"), qstr(plan.contextUri));
    if (plan.useOffsetIndex)
      body.insert(QStringLiteral("offset"), QJsonObject{{QStringLiteral("position"), plan.offsetIndex}});
    else
      body.insert(QStringLiteral("offset"), QJsonObject{{QStringLiteral("uri"), qstr(plan.trackUri)}});
    m_shuffle = plan.shuffle;
  } else {
    ordered = true;
    QStringList allUris;
    allUris.reserve(qsizetype(plan.uris.size()));
    for (const auto &u : plan.uris)
      allUris << qstr(u);
    m_lastUris = allUris;
    m_orderedQueueDevice = device;
    const int start = qMax(0, plan.offsetIndex - 20);
    const QStringList window = allUris.mid(start, 200);
    body.insert(QStringLiteral("uris"), QJsonArray::fromStringList(window));
    body.insert(QStringLiteral("offset"), QJsonObject{{QStringLiteral("position"), plan.offsetIndex - start}});
    m_shuffle = false;
  }
  m_isPlaying = true;
  setPositionBase(plan.positionMs);
  m_tickTimer.start();
  emit stateChanged();
  sendPlay(body, device, false, ordered);
  trackResume(snap);
  if (!ordered && plan.shuffle) {
    QVariantMap q{{QStringLiteral("state"), true}};
    if (!device.isEmpty())
      q.insert(QStringLiteral("device_id"), device);
    m_api->put(QStringLiteral("/me/player/shuffle"), q, {});
  }
}
