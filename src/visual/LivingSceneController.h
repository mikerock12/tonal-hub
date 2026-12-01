#pragma once
// Controlador Qt/QML para Living Sound 3D (TH-FX-001/002/003) no Windows.
// Persiste preferências versionadas, alimenta o ring buffer SPSC de áudio
// sem bloquear a thread de áudio e expõe status de qualidade e diretor para QML.

#include "LivingSceneEngine.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class LivingSceneController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap settings READ settingsMap NOTIFY settingsChanged)
  Q_PROPERTY(QVariantMap quality READ qualityMap NOTIFY stateChanged)
  Q_PROPERTY(QVariantMap director READ directorMap NOTIFY stateChanged)
  Q_PROPERTY(QVariantMap beat READ beatMap NOTIFY stateChanged)
  Q_PROPERTY(bool animationsRunning READ animationsRunning NOTIFY stateChanged)
  Q_PROPERTY(QString effectiveProfile READ effectiveProfile NOTIFY stateChanged)
  Q_PROPERTY(QString degradeReason READ degradeReason NOTIFY stateChanged)

public:
  explicit LivingSceneController(QObject *parent = nullptr);

  QVariantMap settingsMap() const;
  QVariantMap qualityMap() const;
  QVariantMap directorMap() const;
  QVariantMap beatMap() const;
  bool animationsRunning() const;
  QString effectiveProfile() const;
  QString degradeReason() const;

  Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
  Q_INVOKABLE void resetDefaults();
  Q_INVOKABLE void retryQuality();
  Q_INVOKABLE void toggleDecorativePause();

  Q_INVOKABLE void setTheme(const QString &themeId);
  Q_INVOKABLE void setLyricMode(const QString &mode, const QString &fallbackThemeId = QStringLiteral("tonal"));
  Q_INVOKABLE void onPlaybackState(quint64 epoch, bool playing, bool buffering, bool stopped);
  Q_INVOKABLE void onTrackChange(quint64 epoch, bool manualSkip);
  Q_INVOKABLE void onNaturalEnd(quint64 epoch);
  Q_INVOKABLE void onTransitionProgress(quint64 epoch, quint64 transitionId, bool mixing, float progress);
  Q_INVOKABLE void onSeekConfirmed(quint64 epoch);
  Q_INVOKABLE void reportUnderruns(int totalUnderruns);
  Q_INVOKABLE void stepFrame(float dtSec, float frameTimeMs, bool dropped, int sampleRate, bool sourcePermitted);

  // Thread-safe lock-free PCM tap (chamado pelo AudioEngine fora da UI).
  void pushAudioSamples(const float *interleavedStereo, size_t floatCount) noexcept;

  tonal::visual::LivingSceneEngine &engine() { return m_engine; }
  const tonal::visual::LivingSceneEngine &engine() const { return m_engine; }
  qint64 monoMs() const { return m_clock.elapsed(); }

signals:
  void settingsChanged();
  void stateChanged();

private:
  void loadSettings();
  void saveSettings() const;

  tonal::visual::LivingSceneEngine m_engine;
  QElapsedTimer m_clock;
  qint64 m_lastTrackTransitionMs = 0;
};
