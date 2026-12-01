#pragma once

#include <QDateTime>
#include <QJSEngine>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QJSValue>
#include <QJsonDocument>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <functional>

class QNetworkAccessManager;
class AuthManager;

// Cliente fino da Spotify Web API (https://api.spotify.com/v1).
// - injeta o Bearer token
// - renova o token automaticamente em 401
// - respeita Retry-After em 429
// - expõe call() para o QML com callback JavaScript
class SpotifyApi : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool rateLimited READ isRateLimited NOTIFY rateLimitedChanged)
  Q_PROPERTY(QString rateLimitMessage READ rateLimitMessage NOTIFY rateLimitedChanged)

public:
  using Callback = std::function<void(int status, const QJsonDocument &doc)>;

  SpotifyApi(QNetworkAccessManager *nam, AuthManager *auth,
             QObject *parent = nullptr);
  ~SpotifyApi() override;

  void setJsEngine(QJSEngine *engine) { m_engine = engine; }
  bool isRateLimited() const { return m_rateLimited; }
  QString rateLimitMessage() const;
  Q_INVOKABLE QString refreshRateLimitMessage();

  // path: "/me/player", "me/playlists" ou URL completa (links "next" de
  // paginação)
  void get(const QString &path, const QVariantMap &query, Callback cb);
  void put(const QString &path, const QVariantMap &query,
           const QJsonDocument &body, Callback cb = {},
           std::function<bool()> isCurrent = {}, bool notifyCancellation = false);
  void post(const QString &path, const QVariantMap &query,
            const QJsonDocument &body, Callback cb = {});
  void del(const QString &path, const QVariantMap &query,
           const QJsonDocument &body, Callback cb = {});
  // Import writes never retry an uncertain 5xx POST (could duplicate a list).
  void raw(const QByteArray &method,const QString &path,const QVariantMap &query,
           const QByteArray &body,const QByteArray &contentType,Callback cb,
           std::function<bool()> isCurrent = {});
  void importLookup(const QString &path, const QVariantMap &query, Callback cb,
                    std::function<bool()> isCurrent, std::function<void()> sent, bool manual);
  void setRequestPolicyFile(const QString &path);
  void setSessionCacheFile(const QString &path);
  QVariantMap importBlock();
  int catalogEpoch() const { return m_catalogEpoch; }

  // Para o QML: App.api.call("GET", "/me/playlists", {limit: 50}, null,
  // function(status, data) {...})
  Q_INVOKABLE void call(const QString &method, const QString &path,
                        const QVariantMap &query = {},
                        const QVariant &body = {},
                        const QJSValue &callback = {});

signals:
  void rateLimitedChanged();
  void unauthorized();

private:
  friend class SpotifyRecoveryTests;
  int m_requestDeadlineMs = 30000;
  struct Pending {
    QByteArray verb;
    QUrl url;
    QByteArray body;
    Callback cb;
    int attempts = 0;
    std::function<bool()> isCurrent;
    QByteArray contentType = "application/json";
    bool retryServer = true;
    // Opt-in for serialized controls: release their slot on supersession.
    bool notifyCancellation = false;
    bool mass = false;
    bool manual = false;
    std::function<void()> sent;
  };

  QUrl buildUrl(const QString &path, const QVariantMap &query) const;
  void enqueue(Pending p);
  void send(Pending p);
  void flushWaiting(bool tokenOk);
  QString cooldownKey(const Pending &p) const;
  void expireCooldowns();
  QString blockedKey(const QString &family) const;
  QJsonDocument blockReply(const QString &key, bool local) const;
  void saveRequestPolicy() const;
  void drainRequests();
  void onClientIdChanged();

  static qint64 sessionTtlMs(const QUrl &url);
  QJsonDocument cachedSession(const QUrl &url, bool allowStale);
  void rememberSession(const QUrl &url, const QJsonDocument &doc, qint64 rawBytes, int epoch);
  void invalidateSessionCache(const QByteArray &verb, const QUrl &url);
  void loadSessionCache();
  void saveSessionCache();
  static QString computeClientHash(const QString &clientId);
  qint64 steadyNowMs() const;
  static QString currentBootId();

  QNetworkAccessManager *m_nam;
  AuthManager *m_auth;
  QPointer<QJSEngine> m_engine;
  QList<Pending> m_waiting; // aguardando refresh do token
  QList<Pending> m_foregroundQueue;
  bool m_rateLimited = false;
  QHash<QString, QDeadlineTimer> m_cooldowns;
  struct Limit { QString reason, family, bootId; qint64 retryAfter, received, deadline, monotonic, baseWall, baseElapsed; };
  QHash<QString, Limit> m_limits;
  QString m_policyFile;
  QString m_clientIdHash;
  QElapsedTimer m_policyClock;
  QList<qint64> m_starts;
  bool m_massInFlight = false;
  int m_foregroundInFlight = 0;
  struct CatalogPage { QUrl url; QJsonDocument doc; QDeadlineTimer expires; };
  QList<CatalogPage> m_catalogPages; // only public artist discography, 32 pages / 10 min
  struct SessionPage { QUrl url; QJsonDocument doc; qint64 savedAt; qint64 ttlMs; qint64 bytes; };
  QList<SessionPage> m_sessionCache;
  qint64 m_sessionCacheBytes = 0;
  QString m_sessionCacheFile;
  bool m_sessionCacheDirty = false;
  QHash<QString, QList<Pending>> m_inFlightGets;
  int m_catalogEpoch = 0;
};
