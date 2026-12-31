#pragma once

#include "audio/AudioEngine.hpp"
#include "playback/PlaybackMemoryStore.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <functional>

class SpotifyApi;
class LibrespotProcess;
class AuthManager;
class ListeningMix;

// Estado de reprodução + comandos (play, pause, próxima, seek, volume...).
// O estado vem de GET /me/player; a posição da barra é interpolada localmente
// para não precisar consultar a API a cada segundo.
class Player : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY trackChanged)
  Q_PROPERTY(QString trackName READ trackName NOTIFY trackChanged)
  Q_PROPERTY(QString trackUri READ trackUri NOTIFY trackChanged)
  Q_PROPERTY(QVariantList artists READ artists NOTIFY trackChanged)
  Q_PROPERTY(QString artistsText READ artistsText NOTIFY trackChanged)
  Q_PROPERTY(QString albumName READ albumName NOTIFY trackChanged)
  Q_PROPERTY(QString albumUri READ albumUri NOTIFY trackChanged)
  Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY trackChanged)
  Q_PROPERTY(QString coverUrlLarge READ coverUrlLarge NOTIFY trackChanged)
  Q_PROPERTY(int durationMs READ durationMs NOTIFY trackChanged)
  Q_PROPERTY(QString contextUri READ contextUri NOTIFY stateChanged)
  Q_PROPERTY(QString contextTitle READ contextTitle NOTIFY stateChanged)
  Q_PROPERTY(bool hasRestoredSession READ hasRestoredSession NOTIFY stateChanged)
  Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
  Q_PROPERTY(bool shuffle READ shuffle NOTIFY stateChanged)
  Q_PROPERTY(QString repeatMode READ repeatMode NOTIFY stateChanged)
  Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
  // Posição no som: desconta a pré-rolagem das transições.
  Q_PROPERTY(int positionMs READ displayPositionMs NOTIFY positionChanged)
  Q_PROPERTY(bool liked READ liked NOTIFY likedChanged)
  Q_PROPERTY(QString activeDeviceId READ activeDeviceId NOTIFY stateChanged)
  Q_PROPERTY(QString activeDeviceName READ activeDeviceName NOTIFY stateChanged)
  Q_PROPERTY(bool playingHere READ playingHere NOTIFY stateChanged)
  Q_PROPERTY(QString localDeviceId READ localDeviceId NOTIFY localDeviceChanged)
  Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
  Q_PROPERTY(bool queuePartial READ queuePartial NOTIFY queueChanged)
  Q_PROPERTY(QString queueEditToken READ queueEditToken NOTIFY queueChanged)
  Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
  // Transições entre as músicas da fila (efeitos de DJ).
  Q_PROPERTY(bool transitionsEnabled READ transitionsEnabled WRITE setTransitionsEnabled NOTIFY transitionsChanged)
  Q_PROPERTY(bool trimSilenceEnabled READ trimSilenceEnabled WRITE setTrimSilenceEnabled NOTIFY transitionsChanged)
  Q_PROPERTY(QString transitionEffect READ transitionEffect WRITE setTransitionEffect NOTIFY transitionsChanged)
  // Fim da música atual com o efeito (3–10 s).
  Q_PROPERTY(int transitionSeconds READ transitionSeconds WRITE setTransitionSeconds NOTIFY transitionsChanged)
  // Quanto do começo da próxima entra na mescla (3–10 s).
  Q_PROPERTY(int transitionIntroSeconds READ transitionIntroSeconds WRITE setTransitionIntroSeconds NOTIFY transitionsChanged)
  Q_PROPERTY(QString transitionCurve READ transitionCurve WRITE setTransitionCurve NOTIFY transitionsChanged)
  Q_PROPERTY(double transitionIntensity READ transitionIntensity WRITE setTransitionIntensity NOTIFY transitionsChanged)
  Q_PROPERTY(QVariantList transitionEffects READ transitionEffects CONSTANT)
  Q_PROPERTY(bool transitionsAvailable READ transitionsAvailable NOTIFY transitionsChanged)
  Q_PROPERTY(QString transitionStatus READ transitionStatus NOTIFY transitionsChanged)

public:
  Player(SpotifyApi *api, LibrespotProcess *librespot, AuthManager *auth,
         QObject *parent = nullptr);
  ~Player() override;
  void setAudioEngine(tonal::audio::AudioEngine *engine);
  void setListeningMix(ListeningMix *mix) { m_listeningMix = mix; }
  void setMemoryFile(const QString &path);
  bool loadPlaybackMemory();
  void savePlaybackMemoryNow();
  void clearPlaybackMemory();
  bool localPlayback() const { return m_audio && m_audio->localActive(); }

  bool hasTrack() const { return localPlayback() || !m_trackUri.isEmpty(); }
  QString trackName() const {
    return localPlayback() ? m_audio->localName() : m_trackName;
  }
  QString trackUri() const {
    return localPlayback() ? QStringLiteral("local:audio") : m_trackUri;
  }
  QVariantList artists() const {
    return localPlayback() ? QVariantList{} : m_artists;
  }
  QString artistsText() const;
  QString albumName() const {
    return localPlayback() ? QStringLiteral("Arquivo local") : m_albumName;
  }
  QString albumUri() const { return localPlayback() ? QString() : m_albumUri; }
  QString coverUrl() const { return localPlayback() ? QString() : m_coverUrl; }
  QString coverUrlLarge() const {
    return localPlayback() ? QString() : m_coverUrlLarge;
  }
  int durationMs() const {
    return localPlayback() ? m_audio->durationMs() : m_durationMs;
  }
  QString contextUri() const { return m_contextUri; }
  QString contextTitle() const { return m_contextTitle; }
  bool hasRestoredSession() const { return m_restoredPending; }
  bool isPlaying() const {
    return localPlayback() ? m_audio->localPlaying() : m_isPlaying;
  }
  bool shuffle() const { return !localPlayback() && m_shuffle; }
  QString repeatMode() const {
    return localPlayback() ? QStringLiteral("off") : m_repeatMode;
  }
  int volume() const { return m_volume; }
  int positionMs() const;
  int displayPositionMs() const;
  bool liked() const { return !localPlayback() && m_liked; }
  QString activeDeviceId() const { return m_activeDeviceId; }
  QString activeDeviceName() const {
    return localPlayback() ? QStringLiteral("Saída local") : m_activeDeviceName;
  }
  bool playingHere() const {
    return localPlayback() ||
           (!m_localDeviceId.isEmpty() && m_activeDeviceId == m_localDeviceId);
  }
  QString localDeviceId() const { return m_localDeviceId; }
  QVariantList queue() const { return m_queue; }
  bool queuePartial() const { return m_queuePartial; }
  QVariantList preparedQueue() const {return m_orderedRows;}
  bool queueEditPending() const{return m_queueEditPending || m_queueEditInFlight != 0;}
  void reconcileJamQueue(const QVariantList &rows){if(rows.isEmpty()||rows.first().toMap().value("uri").toString()!=m_trackUri)return;setOrderedQueue(rows);emit orderedQueueEdited(rows);queueFromOrderedRows();}
  QVariantList knownQueueForJam() const;
  void setQueueCapacityExceeded(bool exceeded);
  QVariantList devices() const { return m_devices; }
  bool transitionsEnabled() const { return m_transitionsEnabled; }
  void setTransitionsEnabled(bool enabled);
  bool trimSilenceEnabled() const { return m_trimSilenceEnabled; }
  void setTrimSilenceEnabled(bool enabled);
  QString transitionEffect() const { return m_transitionEffect; }
  void setTransitionEffect(const QString &effect);
  int transitionSeconds() const { return m_transitionSeconds; }
  void setTransitionSeconds(int seconds);
  int transitionIntroSeconds() const { return m_transitionIntroSeconds; }
  void setTransitionIntroSeconds(int seconds);
  QString transitionCurve() const { return m_transitionCurve; }
  void setTransitionCurve(const QString &curve);
  double transitionIntensity() const { return m_transitionIntensity; }
  void setTransitionIntensity(double intensity);
  QVariantList transitionEffects() const;
  bool transitionsAvailable() const;
  QString transitionStatus() const { return m_transitionStatus; }

  Q_INVOKABLE void togglePlay();
  Q_INVOKABLE void pause();
  Q_INVOKABLE void next();
  Q_INVOKABLE void previous();
  Q_INVOKABLE void seek(int ms);
  Q_INVOKABLE void setVolume(int percent);
  // Mudo: guarda o volume anterior (persistido) e o restaura ao reativar.
  Q_INVOKABLE void toggleMute();
  Q_INVOKABLE void toggleShuffle();
  Q_INVOKABLE void cycleRepeat();
  Q_INVOKABLE void toggleLike();
  // Toca um álbum/playlist/artista. offsetUri ou offsetIndex escolhem a faixa
  // inicial.
  Q_INVOKABLE void playContext(const QString &contextUri,
                               const QString &offsetUri = {},
                               int offsetIndex = -1,
                               const QString &contextTitle = {});
  // Toca uma lista solta de faixas (ex.: resultados de busca).
  Q_INVOKABLE void playUris(const QStringList &uris, int offsetIndex = 0);
  Q_INVOKABLE void playOrderedUris(const QStringList &uris);
  void playSavedQueue(const QVariantList &tracks, int index);
  bool applyQueueEdit(const QVariantList &rows);
  // Linhas do mix aplicado (título, artista, capa, Descoberta) para a Fila.
  Q_INVOKABLE void setOrderedQueue(const QVariantList &rows);
  Q_INVOKABLE void addToQueue(const QString &uri);
  Q_INVOKABLE void insertInQueue(const QVariantMap &track,int placement);
  Q_INVOKABLE void insertTracksInQueue(const QVariantList &tracks,int placement);
  // sourceTotal: músicas da playlist/álbum de origem (pode passar do que foi carregado para a fila).
  Q_INVOKABLE void insertTracksInQueueFrom(const QVariantList &tracks,int placement,int sourceTotal);
  // 0.20.0: teto da fila (tonal::playback::kQueueMaxEntries, inclui a atual).
  Q_INVOKABLE int queueMaxEntries() const;
  Q_INVOKABLE bool editQueue(const QString &token,const QVariantList &order);
  Q_INVOKABLE bool playQueueEntry(const QString &token, int index);
  QString queueEditToken() const;
  Q_INVOKABLE void transferTo(const QString &deviceId);
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void refreshQueue();
  Q_INVOKABLE void refreshDevices();

signals:
  void transitionsChanged();
  void playbackRequested();
  void trackChanged();
  void stateChanged();
  void volumeChanged();
  void positionChanged();
  void likedChanged();
  void localDeviceChanged();
  void queueChanged();
  void queueRefreshFinished(int status);
  void orderedQueueEdited(const QVariantList &rows);
  // Uma seleção comum (não um mix) substituiu a reprodução.
  void selectionReplaced();
  void devicesChanged();
  void message(const QString &text);

private:
  friend class SpotifyRecoveryTests;
  void cancelResume();
  void applyState(const QJsonObject &obj, bool acceptVolume = true);
  void dispatchVolume();
  void cancelVolume();
  void clearState();
  bool holdForResume();
  void trackResume(const tonal::playback::PlaybackSnapshot &snap);
  bool awaitingResume(const QString &uri, bool playing);
  void refreshSoon(int ms = 400);
  void scheduleNextPoll();
  void checkLiked();
  void loadContextQueue(const QString &path, const QString &context,
                        std::function<bool()> valid, std::function<void(QVariantList,bool)> done,
                        QVariantList rows = {}, QJsonObject album = {}, int page = 0);
  void findLocalDevice(int attemptsLeft);
  QString targetDeviceForPlay() const;
  void sendPlay(const QJsonObject &body, const QString &deviceId,
                bool retried = false, bool ordered = false);
  void setPositionBase(int ms);
  void rememberForResume();
  void resumeAfterEngineRestart();
  void scheduleMemorySave(int delayMs = 1500);
  tonal::playback::PlaybackSnapshot buildMemorySnapshot(tonal::playback::QueueOrigin *origin = nullptr) const;
  void applyRestoredSnapshotToUi(const tonal::playback::PlaybackSnapshot &snap);
  void resumeRestoredPlayback();
  void clearRestoredPending();

  SpotifyApi *m_api;
  LibrespotProcess *m_librespot;
  AuthManager *m_auth;
  tonal::audio::AudioEngine *m_audio = nullptr;
  ListeningMix *m_listeningMix = nullptr;
  PlaybackMemoryStore m_memory;
  QTimer m_memorySaveTimer;
  QElapsedTimer m_memoryPeriodicClock;
  tonal::playback::PlaybackSnapshot m_restoredSnapshot;
  bool m_restoredPending = false;
  bool m_deferredRestorePlay = false;
  // Retomada enviada ao motor e ainda não confirmada pelo Spotify: a fila e a
  // posição continuam guardadas para o caso de o motor cair ou não carregar.
  std::optional<tonal::playback::PlaybackSnapshot> m_unconfirmed;
  QElapsedTimer m_unconfirmedClock;
  bool m_unconfirmedRetried = false;
  int m_resumeConfirmMs = 15000;
  QString m_contextTitle;

  QTimer m_pollTimer;
  QTimer m_tickTimer;
  QTimer m_volumeTimer;
  QElapsedTimer m_volumeIntentClock;
  QElapsedTimer m_volumeSentClock;
  // Desde quando o motor voltou a ficar pronto: um volume remoto muito
  // diferente logo depois é o valor inicial do motor, não escolha do usuário.
  QElapsedTimer m_engineReadyClock;
  void reassertVolume();
  uint64_t m_volumeGeneration = 0;
  uint64_t m_volumeRouteGeneration = 0;
  bool m_volumeInFlight = false;
  QString m_volumeDevice;
  // Seek: a posição aparece na hora; o pedido à Web API sai uma vez, com a
  // última posição pedida, e um GET atrasado não puxa a barra de volta.
  QTimer m_seekTimer;
  QElapsedTimer m_seekClock;
  int m_seekTarget = -1;
  uint64_t m_seekGeneration = 0;
  bool seekSettling(int remoteMs) const;
  void cancelSeek();
  // Repetição escolhida pelo usuário; o librespot a zera a cada nova seleção.
  QString m_repeatWanted = QStringLiteral("off");
  QElapsedTimer m_repeatClock;
  QElapsedTimer m_selectionClock;
  QVariantList m_orderedRows;
  QString m_orderedQueueDevice;
  QList<QPair<QVariantMap,int>> m_queueInsertions;
  int m_queueRequested = 0;
  bool m_queueEditPending=false;
  quint64 m_queueEditSerial=0, m_queueEditInFlight=0;
  QStringList m_sentQueueUris;
  QString m_sentQueueDevice;
  bool m_queueCapacityExceeded=false;
  void dispatchQueueEdit();
  void finishQueueEdit(quint64 serial, bool accepted);
  bool queueEditingAvailable() const;
  quint64 m_queueRevision=0;
  QString m_queueTrack,m_queueDevice;
  QString m_queueContext;
  void publishQueue(QVariantList rows, bool partial = false);
  bool m_queuePartial=false;
  // Fila que este aparelho já aceitou (memória de reprodução ou edição). Uma
  // janela parcial do Spotify não volta a travar a edição enquanto ela valer.
  bool m_deviceQueueKnown=false;
  quint64 m_queueReadSerial=0;
  QStringList m_queueReadKey;
  QString m_queueCatalogUri;
  QVariantList m_queueCatalogRows;
  QElapsedTimer m_queueCatalogAge;
  QVariantList queueForEditing() const;
  bool commitQueueEdit(const QVariantList &rows);
  QString m_queueEditAnchor,m_queueEditDevice;
  void reapplyRepeat(const QString &deviceId);
  void skipLeavesTrackRepeat();
  bool queueFromOrderedRows();
  void maybeArmTransition();
  void updateTransitionResult();
  void cancelTransition();
  bool m_transitionsEnabled = false;
  bool m_trimSilenceEnabled = false;
  QString m_transitionEffect = QStringLiteral("random");
  QString m_transitionCurve = QStringLiteral("equal-power");
  double m_transitionIntensity = 1.0;
  int m_transitionSeconds = 6, m_transitionIntroSeconds = 6;
  int m_lastTransition = -1;
  QString m_transitionArmedUri, m_transitionStatus;
  QElapsedTimer m_transitionGuard;
  // Ocorrência no PCM (sequência de marcadores do librespot) armada e a que
  // a faixa exibida comprovadamente descreve; -1 = nenhuma.
  qint64 m_transitionArmedSeq = -1, m_trackInfoSeq = -1;
  // Pedido enviado ao motor e o último resultado já mostrado.
  quint64 m_transitionRequest = 0, m_transitionShown = 0;
  QElapsedTimer m_transitionRequestClock;
  QElapsedTimer m_positionClock;
  QElapsedTimer m_transportIntentClock;
  uint64_t m_transportGeneration = 0;
  int m_positionBase = 0;
  int m_pendingVolume = -1;
  bool m_requestInFlight = false;

  QString m_trackName, m_trackUri, m_albumName, m_albumUri, m_coverUrl,
      m_coverUrlLarge;
  QVariantList m_artists;
  int m_durationMs = 0;
  QString m_contextUri;
  bool m_isPlaying = false;
  bool m_shuffle = false;
  QString m_repeatMode = QStringLiteral("off");
  int m_volume = 60;
  bool m_liked = false;
  QString m_activeDeviceId, m_activeDeviceName, m_localDeviceId;
  QVariantList m_queue, m_devices;

  // Lista do último playUris (busca, populares): a retomada precisa dela para
  // não perder a fila.
  QStringList m_lastUris;
  // O que retomar quando o motor voltar depois de perder a sessão (vazio =
  // nada).
  QJsonObject m_resumeBody;
  bool m_resumeShuffle = false;
  QString m_resumeRepeat;
  bool m_resumeInFlight = false;
  int m_resumeAttempts = 0;
  uint64_t m_resumeGeneration = 0;
};
