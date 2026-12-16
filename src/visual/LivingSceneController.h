#pragma once
// Controlador Qt/QML para Living Sound 3D (TH-FX-001/002/003) no Windows.
// Persiste as preferências, alimenta o anel SPSC de áudio sem bloquear a thread
// de áudio, recebe os eventos reais de reprodução e avança o diretor visual num
// relógio próprio enquanto alguma superfície animada estiver visível.

#include "LivingSceneEngine.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class LivingSceneController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap settings READ settingsMap NOTIFY settingsChanged)
  Q_PROPERTY(QVariantMap quality READ qualityMap NOTIFY qualityChanged)
  Q_PROPERTY(QVariantMap director READ directorMap NOTIFY stateChanged)
  Q_PROPERTY(QVariantMap beat READ beatMap NOTIFY stateChanged)
  Q_PROPERTY(bool animationsRunning READ animationsRunning NOTIFY qualityChanged)
  Q_PROPERTY(bool decorationsAnimated READ decorationsAnimated NOTIFY qualityChanged)
  Q_PROPERTY(QString effectiveProfile READ effectiveProfile NOTIFY qualityChanged)
  Q_PROPERTY(QString degradeReason READ degradeReason NOTIFY qualityChanged)
  Q_PROPERTY(bool previewActive MEMBER m_previewActive NOTIFY previewChanged)
  Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)

public:
  explicit LivingSceneController(QObject *parent = nullptr);

  QVariantMap settingsMap() const;
  QVariantMap qualityMap() const;
  QVariantMap directorMap() const;
  QVariantMap beatMap() const;
  bool animationsRunning() const;
  bool decorationsAnimated() const;
  QString effectiveProfile() const;
  QString degradeReason() const;
  bool playing() const { return m_playing; }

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
  // Interação direta com o Papai Noel (clique/toque): aceno ou sino por um instante.
  Q_INVOKABLE void pokeSanta(const QString &pose, int durationMs = 1600);

  // Superfícies (LivingSceneItem) avisam quando o relógio delas está rodando.
  void setSurfaceRunning(QObject *surface, bool running);
  void reportSurfaceFrame(float workMs, bool dropped);

  // Thread-safe lock-free PCM tap (chamado pelo AudioEngine fora da UI).
  void pushAudioSamples(const float *interleavedStereo, size_t floatCount) noexcept;

  tonal::visual::LivingSceneEngine &engine() { return m_engine; }
  const tonal::visual::LivingSceneEngine &engine() const { return m_engine; }
  qint64 monoMs() const { return m_clock.elapsed(); }
  bool sourcePermitted() const { return m_sourcePermitted; }
  void setSourcePermitted(bool permitted) { m_sourcePermitted = permitted; }
  void setSampleRate(int rate) { m_sampleRate = rate > 0 ? rate : 44100; }

signals:
  void previewChanged();
  void settingsChanged();
  void stateChanged();
  void qualityChanged();

private:
  void loadSettings();
  void saveSettings() const;
  void tick();
  void updateTimer();
  void emitQualityIfChanged();

  tonal::visual::LivingSceneEngine m_engine;
  QElapsedTimer m_clock;
  QTimer m_timer;
  QSet<QObject *> m_runningSurfaces;
  qint64 m_lastTickMs = 0;
  qint64 m_lastTrackTransitionMs = 0;
  qint64 m_pokeUntilMs = 0;
  QString m_pokePose;
  bool m_previewActive = false;
  bool m_playing = false;
  bool m_buffering = false;
  bool m_stopped = true;
  quint64 m_epoch = 0;
  int m_sampleRate = 44100;
  bool m_sourcePermitted = true;
  QString m_lastQualityKey;
};
