#pragma once
#include <QCache>
#include <QDate>
#include <QObject>
#include "LocalStories.h"
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QElapsedTimer>
#include <QThread>
#include <QVariantList>
#include <QSet>
#include <QJsonDocument>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
#include "lyrics/LyricsEngine.hpp"

class MusicCompanion : public QObject {
  friend class ListeningMix;
  Q_OBJECT
  Q_PROPERTY(LocalStories* stories READ stories CONSTANT)
  Q_PROPERTY(bool statisticsBusy READ statisticsBusy NOTIFY statisticsChanged)
  Q_PROPERTY(QVariantMap statisticsReport READ statisticsReport NOTIFY statisticsChanged)
  Q_PROPERTY(QVariantList homeAlbums READ homeAlbums NOTIFY homeAlbumsChanged)
  Q_PROPERTY(bool homeHistoryError READ homeHistoryError NOTIFY homeAlbumsChanged)
  Q_PROPERTY(QVariantMap storageInfo READ storageInfo NOTIFY changed)
  Q_PROPERTY(bool backupBusy READ backupBusy NOTIFY backupChanged)
  Q_PROPERTY(qint64 backupBytes READ backupBytes NOTIFY backupChanged)
  Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
  Q_PROPERTY(QVariantMap artistNotes READ artistNotes NOTIFY artistNotesChanged)
  Q_PROPERTY(QVariantList favorites READ favorites NOTIFY changed)
  Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
  Q_PROPERTY(QVariantList lines READ lines NOTIFY lyricsChanged)
  Q_PROPERTY(QString lyricStatus READ lyricStatus NOTIFY lyricsChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY lyricsChanged)
  Q_PROPERTY(bool historyEnabled READ historyEnabled WRITE setHistoryEnabled NOTIFY changed)
  Q_PROPERTY(QString background READ background WRITE setBackground NOTIFY changed)
  Q_PROPERTY(QString photo READ photo WRITE setPhoto NOTIFY changed)
  Q_PROPERTY(QVariantList searches READ searches NOTIFY changed)
  Q_PROPERTY(bool syncEnabled READ syncEnabled WRITE setSyncEnabled NOTIFY lyricsChanged)
  Q_PROPERTY(int syncOffset READ syncOffset NOTIFY lyricsChanged)
  Q_PROPERTY(QVariantMap lyricStyle READ lyricStyle NOTIFY changed)
  Q_PROPERTY(QVariantMap lyricProviders READ lyricProviders NOTIFY changed)
  // 0.24.0: modo da letra compartilhado entre Tonalify, IndieTonal e Tonal Hub (original | bilingual |
  // translation_only), fonte/método da tradução e serviços sem chave (0.25.0: MyMemory e depois Google).
  Q_PROPERTY(QString lyricViewMode READ lyricViewMode WRITE setLyricViewMode NOTIFY lyricViewModeChanged)
  Q_PROPERTY(QVariantMap translationInfo READ translationInfo NOTIFY lyricsChanged)
  Q_PROPERTY(QString lyricSource READ lyricSource NOTIFY lyricsChanged)
  // Créditos e link da fonte da letra exibida (Unison exige crédito a quem enviou).
  Q_PROPERTY(QVariantMap lyricSourceInfo READ lyricSourceInfo NOTIFY lyricsChanged)
  Q_PROPERTY(QVariantList sourceTestResults READ sourceTestResults NOTIFY sourceTestChanged)
  Q_PROPERTY(bool sourceTesting READ sourceTesting NOTIFY sourceTestChanged)
  Q_PROPERTY(QVariantList translationProviders READ translationProviders NOTIFY translationProvidersChanged)
  Q_PROPERTY(QString manualTranslationProvider READ manualTranslationProvider WRITE setManualTranslationProvider NOTIFY translationProvidersChanged)
  Q_PROPERTY(QObject* driveSync READ driveSync CONSTANT)
public:
  explicit MusicCompanion(QObject *parent=nullptr,const QString &root={});
  ~MusicCompanion() override;
  QVariantMap current() const {return m_current;}
  // 0.22.0: pedido ao MusicBrainz pelo mesmo throttle comum (1,25 s e Retry-After) para outros
  // serviços, como a origem dos artistas da fila (ArtistOrigins). Só aceita musicbrainz.org.
  void musicBrainz(const QUrl &u,std::function<void(int,const QJsonDocument &)> done,std::function<bool()> active={}){if(u.host()==QLatin1String("musicbrainz.org"))get(u,std::move(done),std::move(active));}
  QVariantMap artistNotes() const {return m_artistNotes;}
  Q_INVOKABLE void loadArtistNotes();
  Q_INVOKABLE void retryArtistNotes();
  Q_INVOKABLE void cancelArtistNotes(){++m_artistGeneration;m_artistName.clear();}
  static QVariantMap artistFacts(const QJsonObject &);
  static QString artistFromRelease(const QJsonObject &,const QString &name,const QString &album);
  static QString linkedArtist(const QJsonObject &url);
  static QString memberAge(const QString &born,const QString &died,const QDate &today);
  static QString memberLine(const QVariantMap &member,const QDate &today);
  QVariantList favorites() const;
  QVariantList playlists() const;
  QVariantList lines() const{return m_lines;}
  QString lyricStatus() const{return m_lyricStatus;}
  bool busy() const{return m_busy;}
  bool historyEnabled() const{return m_data.value("history").toBool(true);}
  void setHistoryEnabled(bool);
  void rememberTracks(const QVariantList&);
  QJsonObject storedTrack(const QString &id) const;
  Q_INVOKABLE void requestLibraryPage(const QString &after, const QString &search, const QString &playlist, bool favorites, bool shake, int seed);
  Q_INVOKABLE void requestLibraryQueue(const QString &playlist,int position,bool shake,int seed);
  Q_INVOKABLE void cancelLibraryPage(){++(*m_libraryRequest);++m_libraryQueueRequest;}
  QString background() const{return m_data.value("background").toString("Aurora");}
  void setBackground(const QString &);
  QString photo() const{return m_data.value("photo").toString();}
  void setPhoto(const QString &);
  QVariantList searches() const;
  QVariantMap lyricStyle() const;
  Q_INVOKABLE static QStringList lyricFonts();
  Q_INVOKABLE static QStringList lyricEffects();
  Q_INVOKABLE void rememberSearch(const QString &);
  Q_INVOKABLE void forgetSearch(const QString &query={});
  Q_INVOKABLE void setLyricStyle(const QString &,const QVariant &);
  Q_INVOKABLE void resetChristmasLyricPreset();
  QVariantMap lyricProviders() const;
  Q_INVOKABLE void setLyricProvider(const QString &id,bool enabled);
  QString lyricViewMode() const{return m_viewMode;}
  void setLyricViewMode(const QString &mode);
  QVariantMap translationInfo() const{return m_translationInfo;}
  QString lyricSource() const{return m_lyricSourceLabel;}
  QVariantMap lyricSourceInfo() const{return m_lyricSourceInfo;}
  QVariantList sourceTestResults() const{return m_sourceTestResults;}
  bool sourceTesting() const{return m_sourceTesting;}
  // Consulta cada fonte habilitada para a música atual (ou uma faixa de referência) e cada tradutor.
  Q_INVOKABLE void testSources();
  QVariantList translationProviders() const;
  QString manualTranslationProvider() const;
  void setManualTranslationProvider(const QString &id);
  Q_INVOKABLE void setTranslationProvider(const QString &id,bool enabled);
  Q_INVOKABLE QVariantList lyricSourceRegistry() const;
  Q_INVOKABLE QVariantList referenceLinks() const;
  // Refaz a tradução com outra fonte ("" = automático) sem trocar a letra nem a reprodução.
  Q_INVOKABLE void translateWith(const QString &providerId);
  bool syncEnabled() const;int syncOffset() const;void setSyncEnabled(bool);
  Q_INVOKABLE void alignLyrics(int row,int position);
  Q_INVOKABLE int lineAt(int position) const;
  Q_INVOKABLE bool exportSyncFeedback(const QUrl &);
  Q_INVOKABLE QVariantMap summary(const QString &kind,const QString &value) const;
  Q_INVOKABLE void mergeMetadata(const QString &key,const QVariantMap &);
  Q_INVOKABLE void refreshMetadata();
  // Ahead of the queue, for a screen waiting on it; false when no lookup will happen now.
  bool lookUpGenre(const QVariantMap &track);
  Q_INVOKABLE void selectTrack(const QVariantMap &);
  Q_INVOKABLE void pulse(bool playing,int positionMs);
  Q_INVOKABLE bool liked(const QVariantMap &) const;
  Q_INVOKABLE void favorite(const QVariantMap &);
  Q_INVOKABLE bool collectionLiked(const QVariantMap &) const;
  Q_INVOKABLE void favoriteCollection(const QVariantMap &);
  Q_INVOKABLE QVariantList collectionFavorites() const;
  void setFavorite(const QVariantMap &,bool);
  Q_INVOKABLE QString createPlaylist(const QString &);
  QString importPlaylist(const QString &name,const QString &description,const QString &cover,
                         const QVariantList &tracks,const QVariantList &audit={},const QString &draftId={},const QString &targetId={});
  static QJsonArray safeImportAudit(const QJsonArray &);
  QString storageFolder() const;   // folder of the personal library (drafts live beside it)
  Q_INVOKABLE QVariantMap playlistDetails(const QString &id) const;
  void updatePlaylistDetails(const QString &id,const QVariantMap &patch);
  void persist(std::function<void(bool)> done);
  QString storageError() const{return m_storageError;}
  Q_INVOKABLE void renamePlaylist(const QString &,const QString &);
  Q_INVOKABLE void deletePlaylist(const QString &);
  Q_INVOKABLE void addToPlaylist(const QString &,const QVariantMap &);
  Q_INVOKABLE void removeFromPlaylist(const QString &,int);
  Q_INVOKABLE QVariantList playlistTracks(const QString &) const;
  Q_INVOKABLE void play(const QVariantList &tracks,int index=0){emit queueRequested(tracks,index);}
  LocalStories* stories()const{return m_stories;}
  Q_INVOKABLE void analyzeStories(int days);
  Q_INVOKABLE void selectStoryPeriod(int days);
  Q_INVOKABLE void cancelStories(){++m_storyRequest;m_stories->cancel();}
  bool statisticsBusy()const{return m_statisticsRunning;}
  QVariantMap statisticsReport() const{return m_statisticsReport;}
  QVariantList homeAlbums() const{return m_homeAlbums;}
  bool homeHistoryError() const{return m_homeHistoryError;}
  Q_INVOKABLE void requestHomeAlbums();
  QVariantMap storageInfo() const;
  Q_INVOKABLE void requestStatistics(int days,const QString &dimension);
  Q_INVOKABLE QVariantMap statistics(int days,const QString &dimension) const;
  Q_INVOKABLE QVariantMap insights(int days) const;
  Q_INVOKABLE void clearHistory();
  Q_INVOKABLE void setGenre(const QString &);
  Q_INVOKABLE void editMetadata(const QString &,const QString &);
  Q_INVOKABLE void fetchLyrics();
  Q_INVOKABLE void reloadLyrics(){if(m_busy)return;m_lyricCache.remove(key(m_current));fetchLyrics();}
  Q_INVOKABLE void translate(const QString &language);
  Q_INVOKABLE void importLyrics(const QString &,bool translation=false);
  // Arquivo TXT/LRC/SRT do próprio usuário (até 256 KiB, UTF-8): lido uma vez, só na memória.
  Q_INVOKABLE bool importLyricsFile(const QUrl &file,bool translation=false);
  Q_INVOKABLE bool useDisplayedLyrics(const QString &trackUri,const QVariantList &lines,const QString &providerId={},const QString &providerLabel={});
  Q_INVOKABLE void seek(int ms){emit seekRequested(ms);}
  bool backupBusy() const{return bool(m_backup);}
  qint64 backupBytes() const{return m_backup?m_backup->bytes.load():0;}
  Q_INVOKABLE void cancelBackup(){if(m_backup)m_backup->canceled=true;}
  Q_INVOKABLE bool exportFullBackup(const QUrl &);
  Q_INVOKABLE bool exportBackup(const QUrl &);
  Q_INVOKABLE bool restoreFullBackup(const QUrl &);
  Q_INVOKABLE bool restoreBackup(const QUrl &);
  // Backup no Google Drive (src/sync/DriveSync): definido pelo programa antes de carregar o QML.
  QObject *driveSync() const{return m_driveSync;}
  void setDriveSync(QObject *sync){m_driveSync=sync;}
  bool playing() const{return m_playing;}
  bool syncBusy() const{return m_syncing;}
  // Backup v2 da biblioteca em memória, gravado na thread de disco. revision = versão dos dados exportados.
  using SyncSnapshot=std::function<void(bool ok,const QByteArray &backup,quint64 revision,const QString &error)>;
  bool syncSnapshot(SyncSnapshot done);
  // Restaura o resultado da mescla; recusa se a biblioteca mudou desde syncSnapshot ou se está tocando.
  bool syncRestore(const QByteArray &backup,quint64 revision,std::function<void(bool ok,const QString &error)> done);
  static QString key(const QVariantMap &);
  static QVariantMap safeTrack(const QVariantMap &);
  static QVariantList parseLyrics(const QString &);
  static QVariantMap tone(const QString &,const QString &genre);
signals:
  void homeAlbumsChanged();
  void backupChanged();
  void libraryChanged();
  void libraryPageReady(const QVariantList &rows, const QString &next, qint64 total);
  void libraryQueueReady(const QVariantList &rows);
  void statisticsChanged();
  void metadataRequested(const QVariantMap &track);
  void artistNotesChanged();
  void changed();void currentChanged();void lyricsChanged();void lyricViewModeChanged();void translationProvidersChanged();void sourceTestChanged();
  void message(const QString &);
  void queueRequested(const QVariantList &,int);
  void seekRequested(int);
  void spotifyFavoriteRequested(const QVariantMap &,bool);
  // O usuário restaurou um arquivo: a sincronização esquece a base para não propagar ausências como exclusões.
  void manualRestoreFinished();
private:
  friend class CompanionTests;
  struct BackupOperation {
    std::atomic_bool canceled=false;
    std::atomic<qint64> bytes=0;
  };
  std::shared_ptr<BackupOperation> m_backup;
  QTimer m_backupTimer;
  bool m_restoring=false;
  QString m_storageError;
  QVariantList m_homeAlbums;bool m_homeRunning=false,m_homeHistoryError=false;
  static QJsonObject validateBackup(const QJsonObject &,const QString &,QString &);
  void applyRestored(const QJsonObject &,const QString &message={});
  static QVariantMap statisticsFor(const QJsonObject &,int,const QString &);
  static QVariantMap insightsFor(const QJsonObject &,int);
  LocalStories *m_stories=nullptr;
  quint64 m_storyRequest=0;
  int m_storyDays=7;
  QVariantMap m_statisticsReport,m_insightsReport;bool m_statisticsRunning=false;
  int m_statisticsDays=-1;QString m_statisticsDimension;quint64 m_statisticsRevision=~quint64(0),m_statisticsGeneration=0;
  QString syncKey() const;void metadataNext();
  void save();void flush();void checkpoint();
  QJsonObject storedTracks(const QStringList &ids) const;
  QJsonObject recentState() const;
  void rememberTrack(const QString &id, const QJsonObject &track);
  void stageTracks(const QVariantList &tracks);
  void acknowledgeLibrary(const QJsonObject &written);
  QJsonObject playlistRecord(const QString &id) const;
  void putPlaylist(const QString &id,const QJsonObject &record);
  QVariantList resolveTracks(const QJsonArray &keys) const;
  mutable QCache<QString,QJsonObject> m_trackCache{512};
  std::shared_ptr<std::atomic<quint64>> m_libraryRequest=std::make_shared<std::atomic<quint64>>(0);
  quint64 m_libraryQueueRequest=0;
  void get(const QUrl &,std::function<void(int,const QJsonDocument &)>,std::function<bool()> active={});
  void getArtistNote(const QUrl &,std::function<void(int,const QJsonDocument &)>);
  void acceptLyrics(const QJsonObject &,const QString &providerLabel=QStringLiteral("LRCLIB"),const QString &providerId=QStringLiteral("lrclib"));
  void setSourceLines(std::vector<tonal::lyrics::engine::Line> lines);
  void applyTranslation(const tonal::lyrics::engine::Translation &translation);
  void runTranslation(const QString &manualProvider);
  bool retryLyrics(int status,int generation);
  void fetchLyricsAttempt();
  void updateTone();
  QJsonObject m_data;
  QVariantMap m_current;
  QVariantMap m_artistNotes;QString m_artistName;int m_artistGeneration=0;
  QHash<QString,QVariantMap> m_artistCache;
  QVariantList m_lines;
  QString m_path,m_lyricStatus="Abra uma música e busque sua letra.",m_session;
  int m_generation=0,m_position=0,m_translationIndex=0;
  int m_lyricRetryCount=0;QString m_lyricRetryKey;
  bool m_playing=false,m_busy=false;
  qint64 m_pendingMs=0,m_sessionMs=0;
  bool m_counted=false;
  QTimer m_saveTimer;
  QElapsedTimer m_clock;
  QNetworkAccessManager m_net;
  QHash<QString,QVariantList> m_lyricCache;
  QHash<QString,QString> m_lyricProviderCache;
  QHash<QString,QString> m_lyricProviderIdCache;
  std::vector<tonal::lyrics::engine::Line> m_source;
  std::optional<tonal::lyrics::engine::Translation> m_translation;
  QVariantMap m_translationInfo;
  QString m_viewMode,m_lyricProviderId,m_lyricSourceLabel;
  QVariantMap m_lyricSourceInfo;QHash<QString,QVariantMap> m_lyricSourceInfoCache;
  QVariantList m_sourceTestResults;bool m_sourceTesting=false;
  QHash<QString,QString> m_translationCache;
  QString m_language;int m_translationRetries=0,m_translationFailures=0;
  QStringList m_metadataQueue;QSet<QString> m_metadataPending;bool m_metadataBusy=false;
  mutable quint64 m_revision=0,m_summaryRevision=~quint64(0);mutable QHash<QString,QVariantMap> m_summary;
  QObject *m_disk=nullptr;QThread m_diskThread;
  QObject *m_driveSync=nullptr;bool m_syncing=false;
  std::shared_ptr<QJsonObject> m_written=std::make_shared<QJsonObject>();
};
