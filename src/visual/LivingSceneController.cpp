#include "LivingSceneController.h"
#include <QSettings>
#include <algorithm>

using namespace tonal::visual;

LivingSceneController::LivingSceneController(QObject *parent) : QObject(parent) {
  m_clock.start();
  loadSettings();
  m_timer.setTimerType(Qt::PreciseTimer);
  m_timer.setInterval(33);
  connect(&m_timer, &QTimer::timeout, this, &LivingSceneController::tick);
  m_lastQualityKey = effectiveProfile();
}

void LivingSceneController::setSurfaceRunning(QObject *surface, bool running) {
  if (!surface)
    return;
  if (running) {
    if (!m_runningSurfaces.contains(surface)) {
      m_runningSurfaces.insert(surface);
      connect(surface, &QObject::destroyed, this, [this, surface] {
        m_runningSurfaces.remove(surface);
        updateTimer();
      }, Qt::UniqueConnection);
    }
  } else {
    m_runningSurfaces.remove(surface);
  }
  updateTimer();
}

void LivingSceneController::updateTimer() {
  if (!m_runningSurfaces.isEmpty()) {
    if (!m_timer.isActive()) {
      m_lastTickMs = monoMs();
      m_timer.start();
    }
  } else {
    m_timer.stop();
  }
}

void LivingSceneController::tick() {
  const qint64 now = monoMs();
  const float dt = std::clamp(float(now - m_lastTickMs) / 1000.0f, 0.004f, 0.05f);
  m_lastTickMs = now;
  m_engine.analyzeAudio(m_sampleRate, now, m_sourcePermitted);
  m_engine.step(dt, now);
  emit stateChanged();
  emitQualityIfChanged();
}

void LivingSceneController::reportSurfaceFrame(float workMs, bool dropped) {
  m_engine.reportFrameMetric(workMs, dropped, monoMs());
  emitQualityIfChanged();
}

void LivingSceneController::emitQualityIfChanged() {
  const auto q = m_engine.quality();
  const QString key = QString::number(int(q.effective)) + QLatin1Char('|') + QString::number(q.targetFps) +
                      QLatin1Char('|') + QString::number(q.maxParticles) + QLatin1Char('|') +
                      QString::fromUtf8(q.degradeReason.c_str());
  if (key != m_lastQualityKey) {
    m_lastQualityKey = key;
    emit qualityChanged();
  }
}

void LivingSceneController::pokeSanta(const QString &pose, int durationMs) {
  const auto &s = m_engine.settings();
  if (!s.santaEnabled || s.decorativePaused)
    return;
  // 0.23.2: a duração segue o clipe escolhido (um ou dois ciclos), limitada a 4 s.
  const int hold = std::clamp(durationMs, 600, 4000);
  m_pokePose = pose.isEmpty() ? QStringLiteral("accent") : pose;
  m_pokeUntilMs = monoMs() + hold;
  emit stateChanged();
  // Garante o fim da reação mesmo sem nenhuma superfície animando o relógio.
  QTimer::singleShot(hold + 50, this, [this] { emit stateChanged(); });
}

void LivingSceneController::loadSettings() {
  QSettings qs;
  qs.beginGroup(QStringLiteral("livingGraphics"));
  LivingSettings s;
  s.profile = qualityProfileFromId(qs.value(QStringLiteral("profile"), QStringLiteral("auto")).toString().toStdString());
  s.imageQuality = std::clamp(qs.value(QStringLiteral("imageQuality"), 2).toInt(), 0, 3);
  s.effectScale = std::clamp(qs.value(QStringLiteral("effectScale"), 1.0).toFloat(), 0.5f, 1.0f);
  s.maxFps = qs.value(QStringLiteral("maxFps"), 0).toInt();
  s.decorativePaused = qs.value(QStringLiteral("decorativePaused"), false).toBool();
  s.reduceMotion = qs.value(QStringLiteral("reduceMotion"), false).toBool();
  s.particlesEnabled = qs.value(QStringLiteral("particlesEnabled"), true).toBool();
  s.particleDensity = std::clamp(qs.value(QStringLiteral("particleDensity"), 1.0).toFloat(), 0.0f, 1.0f);
  s.touchInteraction = qs.value(QStringLiteral("touchInteraction"), true).toBool();
  s.parallaxEnabled = qs.value(QStringLiteral("parallaxEnabled"), true).toBool();
  s.gyroEnabled = qs.value(QStringLiteral("gyroEnabled"), false).toBool();
  s.musicReactiveLights = qs.value(QStringLiteral("musicReactiveLights"), true).toBool();
  s.lightIntensity = std::clamp(qs.value(QStringLiteral("lightIntensity"), 0.85).toFloat(), 0.0f, 1.0f);
  s.lightPattern = std::clamp(qs.value(QStringLiteral("lightPattern"), 0).toInt(), 0, 4);
  s.santaEnabled = qs.value(QStringLiteral("santaEnabled"), true).toBool();
  s.santaScale = std::clamp(qs.value(QStringLiteral("santaScale"), 0.28).toFloat(), 0.20f, 0.46f);
  s.santaReactive = qs.value(QStringLiteral("santaReactive"), true).toBool();
  s.glowAndShadows = qs.value(QStringLiteral("glowAndShadows"), true).toBool();
  s.trackTransitions = qs.value(QStringLiteral("trackTransitions"), true).toBool();
  s.batterySaverRespect = qs.value(QStringLiteral("batterySaverRespect"), true).toBool();
  s.visualOffsetMs = std::clamp(qs.value(QStringLiteral("visualOffsetMs"), 0).toInt(), -500, 500);
  s.themeDecorations = qs.value(QStringLiteral("themeDecorations"), true).toBool();
  s.coverScale = std::clamp(qs.value(QStringLiteral("coverScale"), 1.0).toFloat(), 0.60f, 1.0f);
  qs.endGroup();
  // O menu simplificado não mostra mais "Reduzir movimento" nem "Alta": quem tinha
  // essas escolhas continua com o mesmo efeito e consegue desfazê-lo no menu novo.
  if (s.reduceMotion) {
    s.reduceMotion = false;
    s.decorativePaused = true;
  }
  if (s.profile == QualityProfile::High)
    s.profile = QualityProfile::Ultra;
  m_engine.setSettings(s);
}

void LivingSceneController::saveSettings() const {
  const auto &s = m_engine.settings();
  QSettings qs;
  qs.beginGroup(QStringLiteral("livingGraphics"));
  qs.setValue(QStringLiteral("schemaVersion"), 1);
  qs.setValue(QStringLiteral("profile"), QString::fromLatin1(qualityProfileId(s.profile).data(), int(qualityProfileId(s.profile).size())));
  qs.setValue(QStringLiteral("imageQuality"), s.imageQuality);
  qs.setValue(QStringLiteral("effectScale"), double(s.effectScale));
  qs.setValue(QStringLiteral("maxFps"), s.maxFps);
  qs.setValue(QStringLiteral("decorativePaused"), s.decorativePaused);
  qs.setValue(QStringLiteral("reduceMotion"), s.reduceMotion);
  qs.setValue(QStringLiteral("particlesEnabled"), s.particlesEnabled);
  qs.setValue(QStringLiteral("particleDensity"), double(s.particleDensity));
  qs.setValue(QStringLiteral("touchInteraction"), s.touchInteraction);
  qs.setValue(QStringLiteral("parallaxEnabled"), s.parallaxEnabled);
  qs.setValue(QStringLiteral("gyroEnabled"), s.gyroEnabled);
  qs.setValue(QStringLiteral("musicReactiveLights"), s.musicReactiveLights);
  qs.setValue(QStringLiteral("lightIntensity"), double(s.lightIntensity));
  qs.setValue(QStringLiteral("lightPattern"), s.lightPattern);
  qs.setValue(QStringLiteral("santaEnabled"), s.santaEnabled);
  qs.setValue(QStringLiteral("santaScale"), double(s.santaScale));
  qs.setValue(QStringLiteral("santaReactive"), s.santaReactive);
  qs.setValue(QStringLiteral("glowAndShadows"), s.glowAndShadows);
  qs.setValue(QStringLiteral("trackTransitions"), s.trackTransitions);
  qs.setValue(QStringLiteral("batterySaverRespect"), s.batterySaverRespect);
  qs.setValue(QStringLiteral("visualOffsetMs"), s.visualOffsetMs);
  qs.setValue(QStringLiteral("themeDecorations"), s.themeDecorations);
  qs.setValue(QStringLiteral("coverScale"), double(s.coverScale));
  qs.endGroup();
}

QVariantMap LivingSceneController::settingsMap() const {
  const auto &s = m_engine.settings();
  auto pid = qualityProfileId(s.profile);
  return {
      {"profile", QString::fromLatin1(pid.data(), int(pid.size()))},
      {"imageQuality", s.imageQuality},
      {"effectScale", double(s.effectScale)},
      {"maxFps", s.maxFps},
      {"decorativePaused", s.decorativePaused},
      {"reduceMotion", s.reduceMotion},
      {"particlesEnabled", s.particlesEnabled},
      {"particleDensity", double(s.particleDensity)},
      {"touchInteraction", s.touchInteraction},
      {"parallaxEnabled", s.parallaxEnabled},
      {"gyroEnabled", s.gyroEnabled},
      {"musicReactiveLights", s.musicReactiveLights},
      {"lightIntensity", double(s.lightIntensity)},
      {"lightPattern", s.lightPattern},
      {"santaEnabled", s.santaEnabled},
      {"santaScale", double(s.santaScale)},
      {"santaReactive", s.santaReactive},
      {"glowAndShadows", s.glowAndShadows},
      {"trackTransitions", s.trackTransitions},
      {"batterySaverRespect", s.batterySaverRespect},
      {"visualOffsetMs", s.visualOffsetMs},
      {"themeDecorations", s.themeDecorations},
      {"coverScale", double(s.coverScale)},
  };
}

QVariantMap LivingSceneController::qualityMap() const {
  const auto q = m_engine.quality();
  auto req = qualityProfileId(q.requested);
  auto eff = qualityProfileId(q.effective);
  return {
      {"requested", QString::fromLatin1(req.data(), int(req.size()))},
      {"effective", QString::fromLatin1(eff.data(), int(eff.size()))},
      {"targetFps", q.targetFps},
      {"maxParticles", q.maxParticles},
      {"renderScale", double(q.renderScale)},
      {"allowBlur", q.allowBlur},
      {"allowGlow", q.allowGlow},
      {"running", q.running},
      {"degradeReason", QString::fromUtf8(q.degradeReason.c_str())},
  };
}

QVariantMap LivingSceneController::directorMap() const {
  const auto &d = m_engine.director();
  auto st = directorStateId(d.state);
  auto pose = santaPoseId(d.santaPose);
  const bool poked = monoMs() < m_pokeUntilMs;
  return {
      {"state", QString::fromLatin1(st.data(), int(st.size()))},
      {"santaPose", poked ? m_pokePose : QString::fromLatin1(pose.data(), int(pose.size()))},
      {"poked", poked},
      {"lightGroups", QVariantList{double(d.lightGroups[0]), double(d.lightGroups[1]),
                                   double(d.lightGroups[2]), double(d.lightGroups[3])}},
      {"coverHaloPulse", double(d.coverHaloPulse)},
      {"transitionProgress", double(d.transitionProgress)},
      {"santaOffsetX", double(d.santaOffsetX)},
      {"santaOffsetY", double(d.santaOffsetY)},
      {"santaTiltDeg", double(d.santaTiltDeg)},
      {"santaBounceScale", double(d.santaBounceScale)},
      {"santaTempo", double(d.santaTempo)},
      {"ambientFallback", d.ambientFallback},
  };
}

QVariantMap LivingSceneController::beatMap() const {
  const auto &b = m_engine.beat();
  return {
      {"rms", double(b.rms)},
      {"bass", double(b.bass)},
      {"mid", double(b.mid)},
      {"treble", double(b.treble)},
      {"energy", double(b.energy)},
      {"onsetStrength", double(b.onsetStrength)},
      {"beatConfidence", double(b.beatConfidence)},
      {"bpm", double(b.bpm)},
      {"reactiveActive", b.reactiveActive},
  };
}

bool LivingSceneController::animationsRunning() const { return m_engine.quality().running; }
bool LivingSceneController::decorationsAnimated() const {
  const auto &s = m_engine.settings();
  return s.themeDecorations && !s.decorativePaused && !s.reduceMotion &&
         m_engine.quality().effective != QualityProfile::Static;
}
QString LivingSceneController::effectiveProfile() const {
  auto eff = qualityProfileId(m_engine.quality().effective);
  return QString::fromLatin1(eff.data(), int(eff.size()));
}
QString LivingSceneController::degradeReason() const {
  return QString::fromUtf8(m_engine.quality().degradeReason.c_str());
}

void LivingSceneController::setSetting(const QString &key, const QVariant &value) {
  auto s = m_engine.settings();
  if (key == QLatin1String("profile")) s.profile = qualityProfileFromId(value.toString().toStdString());
  else if (key == QLatin1String("imageQuality")) s.imageQuality = std::clamp(value.toInt(), 0, 3);
  else if (key == QLatin1String("effectScale")) s.effectScale = std::clamp(value.toFloat(), 0.5f, 1.0f);
  else if (key == QLatin1String("maxFps")) s.maxFps = value.toInt();
  else if (key == QLatin1String("decorativePaused")) s.decorativePaused = value.toBool();
  else if (key == QLatin1String("reduceMotion")) s.reduceMotion = value.toBool();
  else if (key == QLatin1String("particlesEnabled")) s.particlesEnabled = value.toBool();
  else if (key == QLatin1String("particleDensity")) s.particleDensity = std::clamp(value.toFloat(), 0.0f, 1.0f);
  else if (key == QLatin1String("touchInteraction")) s.touchInteraction = value.toBool();
  else if (key == QLatin1String("parallaxEnabled")) s.parallaxEnabled = value.toBool();
  else if (key == QLatin1String("gyroEnabled")) s.gyroEnabled = value.toBool();
  else if (key == QLatin1String("musicReactiveLights")) s.musicReactiveLights = value.toBool();
  else if (key == QLatin1String("lightIntensity")) s.lightIntensity = std::clamp(value.toFloat(), 0.0f, 1.0f);
  else if (key == QLatin1String("lightPattern")) s.lightPattern = std::clamp(value.toInt(), 0, 4);
  else if (key == QLatin1String("santaEnabled")) s.santaEnabled = value.toBool();
  else if (key == QLatin1String("santaScale")) s.santaScale = std::clamp(value.toFloat(), 0.20f, 0.46f);
  else if (key == QLatin1String("santaReactive")) s.santaReactive = value.toBool();
  else if (key == QLatin1String("glowAndShadows")) s.glowAndShadows = value.toBool();
  else if (key == QLatin1String("trackTransitions")) s.trackTransitions = value.toBool();
  else if (key == QLatin1String("batterySaverRespect")) s.batterySaverRespect = value.toBool();
  else if (key == QLatin1String("visualOffsetMs")) s.visualOffsetMs = std::clamp(value.toInt(), -500, 500);
  else if (key == QLatin1String("themeDecorations")) s.themeDecorations = value.toBool();
  else if (key == QLatin1String("coverScale")) s.coverScale = std::clamp(value.toFloat(), 0.60f, 1.0f);
  else if (key == QLatin1String("musicReactive")) { s.musicReactiveLights = value.toBool(); s.santaReactive = value.toBool(); }
  else return;
  m_engine.setSettings(s);
  // Escolha explícita de perfil vale na hora, mesmo depois de uma redução automática.
  if (key == QLatin1String("profile") || key == QLatin1String("decorativePaused"))
    m_engine.retryRequestedProfile(monoMs());
  saveSettings();
  emit settingsChanged();
  emit stateChanged();
  emitQualityIfChanged();
}

void LivingSceneController::resetDefaults() {
  m_engine.setSettings(LivingSettings{});
  m_engine.retryRequestedProfile(monoMs());
  saveSettings();
  emit settingsChanged();
  emit stateChanged();
  emitQualityIfChanged();
}

void LivingSceneController::retryQuality() {
  m_engine.retryRequestedProfile(monoMs());
  emit stateChanged();
  emitQualityIfChanged();
}

void LivingSceneController::toggleDecorativePause() {
  setSetting(QStringLiteral("decorativePaused"), !m_engine.settings().decorativePaused);
}

void LivingSceneController::setTheme(const QString &themeId) {
  m_engine.setTheme(themeId.toStdString());
  emit stateChanged();
}

void LivingSceneController::setLyricMode(const QString &mode, const QString &fallbackThemeId) {
  m_engine.setLyricMode(mode.toStdString(), fallbackThemeId.toStdString());
  emit stateChanged();
}

void LivingSceneController::onPlaybackState(quint64 epoch, bool playing, bool buffering, bool stopped) {
  if (epoch == m_epoch && playing == m_playing && buffering == m_buffering && stopped == m_stopped)
    return;
  m_epoch = std::max(m_epoch, epoch);
  m_playing = playing;
  m_buffering = buffering;
  m_stopped = stopped;
  m_engine.onPlaybackState(epoch, playing, buffering, stopped, monoMs());
  emit stateChanged();
}

void LivingSceneController::onTrackChange(quint64 epoch, bool manualSkip) {
  m_epoch = std::max(m_epoch, epoch);
  m_lastTrackTransitionMs = monoMs();
  m_engine.onTrackChange(epoch, manualSkip, m_lastTrackTransitionMs);
  emit stateChanged();
}

void LivingSceneController::onNaturalEnd(quint64 epoch) {
  m_engine.onNaturalEnd(epoch, monoMs());
  emit stateChanged();
}

void LivingSceneController::onTransitionProgress(quint64 epoch, quint64 transitionId, bool mixing, float progress) {
  m_engine.onTransitionProgress(epoch, transitionId, mixing, progress, monoMs());
  emit stateChanged();
}

void LivingSceneController::onSeekConfirmed(quint64 epoch) {
  m_engine.onSeekConfirmed(epoch, monoMs());
  emit stateChanged();
}

void LivingSceneController::reportUnderruns(int totalUnderruns) {
  m_engine.reportSystemConditions(0, false, false, totalUnderruns, m_lastTrackTransitionMs, monoMs());
  emitQualityIfChanged();
}

void LivingSceneController::pushAudioSamples(const float *interleavedStereo, size_t floatCount) noexcept {
  m_engine.pushAudioSamples(interleavedStereo, floatCount);
}
