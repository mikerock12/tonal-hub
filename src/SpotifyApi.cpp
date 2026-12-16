#include "SpotifyApi.h"
#include "AuthManager.h"
#include "NetworkDeadline.h"
#include "SpotifyRequestPolicy.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSysInfo>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <limits>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
const char *kApiBase = "https://api.spotify.com/v1/";

// Erros sempre aparecem; cada chamada com status só com
// QT_LOGGING_RULES="tonal.api.debug=true".
Q_LOGGING_CATEGORY(lcApi, "tonal.api", QtInfoMsg)

QVariant unwrapJs(const QVariant &v) {
  if (v.metaType() == QMetaType::fromType<QJSValue>())
    return v.value<QJSValue>().toVariant();
  return v;
}

QString queryValue(const QVariant &raw) {
  const QVariant v = unwrapJs(raw);
  if (v.metaType().id() == QMetaType::QVariantList ||
      v.metaType().id() == QMetaType::QStringList) {
    QStringList parts;
    for (const QVariant &item : v.toList())
      parts << item.toString();
    return parts.join(QLatin1Char(','));
  }
  if (v.metaType().id() == QMetaType::Bool)
    return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
  return v.toString();
}
} // namespace

namespace policy = spotify_request;

SpotifyApi::SpotifyApi(QNetworkAccessManager *nam, AuthManager *auth,
                       QObject *parent)
    : QObject(parent), m_nam(nam), m_auth(auth) {
  m_policyClock.start();
  m_clientIdHash = computeClientHash(m_auth->clientId());
  connect(m_auth, &AuthManager::tokenRefreshed, this,
          &SpotifyApi::flushWaiting);
  connect(m_auth, &AuthManager::clientIdChanged, this,
          &SpotifyApi::onClientIdChanged);
  connect(m_auth, &AuthManager::authenticatedChanged, this, [this] {
    ++m_catalogEpoch;
    m_catalogPages.clear();
    m_sessionCache.clear();
    m_sessionCacheBytes = 0;
    m_inFlightGets.clear();
    if (!m_auth->isAuthenticated() && !m_sessionCacheFile.isEmpty())
      QFile::remove(m_sessionCacheFile);
  });
}

SpotifyApi::~SpotifyApi() {
  m_inFlightGets.clear();
  if (m_sessionCacheDirty)
    saveSessionCache();
}

QString SpotifyApi::computeClientHash(const QString &clientId) {
  const QString trimmed = clientId.trimmed().toLower();
  if (trimmed.isEmpty())
    return {};
  return QString::fromLatin1(
      QCryptographicHash::hash(trimmed.toUtf8(), QCryptographicHash::Sha256)
          .toHex()
          .left(16));
}

QString SpotifyApi::currentBootId() {
#ifdef _WIN32
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE", 0, KEY_READ, &key) == ERROR_SUCCESS) {
    FILETIME ft{};
    const LSTATUS st = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr,
                                        nullptr, nullptr, nullptr, nullptr, nullptr, &ft);
    RegCloseKey(key);
    if (st == ERROR_SUCCESS && (ft.dwHighDateTime != 0 || ft.dwLowDateTime != 0)) {
      const quint64 ticks = (quint64(ft.dwHighDateTime) << 32) | quint64(ft.dwLowDateTime);
      return QStringLiteral("winboot-%1").arg(ticks);
    }
  }
#endif
  return QString::fromLatin1(QSysInfo::bootUniqueId());
}

qint64 SpotifyApi::steadyNowMs() const {
#ifdef _WIN32
  return qint64(GetTickCount64());
#else
  return m_policyClock.msecsSinceReference() + m_policyClock.elapsed();
#endif
}

void SpotifyApi::onClientIdChanged() {
  const QString nextHash = computeClientHash(m_auth->clientId());
  if (!m_clientIdHash.isEmpty() && !nextHash.isEmpty() &&
      m_clientIdHash != nextHash) {
    ++m_catalogEpoch;
    m_catalogPages.clear();
    m_sessionCache.clear();
    m_sessionCacheBytes = 0;
    m_sessionCacheDirty = false;
    m_inFlightGets.clear();
    if (!m_sessionCacheFile.isEmpty())
      QFile::remove(m_sessionCacheFile);
    m_cooldowns.clear();
    m_limits.clear();
    m_clientIdHash = nextHash;
    saveRequestPolicy();
    if (m_rateLimited) {
      m_rateLimited = false;
      emit rateLimitedChanged();
    }
    return;
  }
  if (!nextHash.isEmpty() && m_clientIdHash != nextHash) {
    m_clientIdHash = nextHash;
    saveRequestPolicy();
  }
}

QString SpotifyApi::rateLimitMessage() const {
  QString bestKey;
  qint64 bestRem = -1;
  bool anyInfinite = false;
  for (auto it = m_cooldowns.cbegin(); it != m_cooldowns.cend(); ++it) {
    if (it.value().hasExpired() && m_limits.value(it.key()).retryAfter >= 0)
      continue;
    if (it.key() == QLatin1String("*")) {
      bestKey = it.key();
      break;
    }
    if (it.value().isForever()) {
      anyInfinite = true;
      bestKey = it.key();
    } else if (!anyInfinite && it.value().remainingTime() > bestRem) {
      bestRem = it.value().remainingTime();
      bestKey = it.key();
    }
  }
  if (bestKey.isEmpty())
    return {};
  const auto limit = m_limits.value(bestKey);
  const auto timer = m_cooldowns.value(bestKey);
  const qint64 remaining = limit.retryAfter < 0
      ? -1
      : (timer.isForever() ? limit.retryAfter : policy::seconds(timer.remainingTime()));
  QString msg = policy::message(limit.reason, remaining);
  if (remaining > 0) {
    const auto until = QDateTime::currentDateTime().addSecs(remaining);
    const QString clock = until.date() == QDate::currentDate()
        ? until.toString(QStringLiteral("HH:mm"))
        : until.toString(QStringLiteral("dd/MM HH:mm"));
    msg += QStringLiteral(" (previsto às %1)").arg(clock);
  }
  return msg;
}

QString SpotifyApi::refreshRateLimitMessage() {
  expireCooldowns();
  return rateLimitMessage();
}

QUrl SpotifyApi::buildUrl(const QString &path, const QVariantMap &query) const {
  QUrl url;
  if (path.startsWith(QLatin1String("https://"))) {
    url = QUrl(path);
  } else {
    QString p = path;
    while (p.startsWith(QLatin1Char('/')))
      p.remove(0, 1);
    url = QUrl(QString::fromLatin1(kApiBase) + p);
  }
  if (!query.isEmpty()) {
    QUrlQuery q(url);
    for (auto it = query.constBegin(); it != query.constEnd(); ++it) {
      const QVariant v = unwrapJs(it.value());
      if (!v.isValid() || v.isNull())
        continue;
      q.removeAllQueryItems(it.key());
      q.addQueryItem(it.key(), QString::fromLatin1(
                                   QUrl::toPercentEncoding(queryValue(v))));
    }
    url.setQuery(q.query(QUrl::FullyEncoded), QUrl::StrictMode);
  }
  if (url.path() == "/v1/search") {
    QUrlQuery q(url);
    bool valid = false;
    const auto requested = q.queryItemValue("limit").toInt(&valid);
    q.removeAllQueryItems("limit");
    q.addQueryItem("limit", QString::number(valid ? qBound(1, requested, 10) : 10));
    url.setQuery(q.query(QUrl::FullyEncoded), QUrl::StrictMode);
  }
  return url;
}

void SpotifyApi::get(const QString &path, const QVariantMap &query,
                     Callback cb) {
  enqueue({"GET", buildUrl(path, query), {}, std::move(cb)});
}

void SpotifyApi::put(const QString &path, const QVariantMap &query,
                     const QJsonDocument &body, Callback cb,
                     std::function<bool()> isCurrent, bool notifyCancellation) {
  Pending pending{"PUT", buildUrl(path, query),
                  body.isNull() ? QByteArray()
                                : body.toJson(QJsonDocument::Compact),
                  std::move(cb)};
  pending.isCurrent = std::move(isCurrent);
  pending.notifyCancellation = notifyCancellation;
  enqueue(std::move(pending));
}

void SpotifyApi::post(const QString &path, const QVariantMap &query,
                      const QJsonDocument &body, Callback cb) {
  enqueue({"POST", buildUrl(path, query),
           body.isNull() ? QByteArray() : body.toJson(QJsonDocument::Compact),
           std::move(cb)});
}

void SpotifyApi::del(const QString &path, const QVariantMap &query,
                     const QJsonDocument &body, Callback cb) {
  enqueue({"DELETE", buildUrl(path, query),
           body.isNull() ? QByteArray() : body.toJson(QJsonDocument::Compact),
           std::move(cb)});
}

void SpotifyApi::call(const QString &method, const QString &path,
                      const QVariantMap &query, const QVariant &body,
                      const QJSValue &callback) {
  QJsonDocument doc;
  const QVariant b = unwrapJs(body);
  if (b.isValid() && !b.isNull())
    doc = QJsonDocument::fromVariant(b);

  QJSValue cbCopy = callback;
  QPointer<QJSEngine> engine = m_engine;
  Callback cb = [cbCopy, engine](int status,
                                 const QJsonDocument &resp) mutable {
    if (!cbCopy.isCallable() || !engine)
      return;
    QJSValue data;
    if (resp.isObject())
      data = engine->toScriptValue(resp.object());
    else if (resp.isArray())
      data = engine->toScriptValue(resp.array());
    else
      data = QJSValue(QJSValue::NullValue);
    const QJSValue result = cbCopy.call({QJSValue(status), data});
    if (result.isError())
      qWarning("Erro no callback QML: %s", qPrintable(result.toString()));
  };

  const QByteArray verb = method.toUpper().toLatin1();
  const QByteArray payload =
      doc.isNull() ? QByteArray() : doc.toJson(QJsonDocument::Compact);
  enqueue({verb, buildUrl(path, query), payload, std::move(cb)});
}
void SpotifyApi::raw(const QByteArray &method,const QString &path,const QVariantMap &query,
                     const QByteArray &body,const QByteArray &contentType,Callback cb,
                     std::function<bool()> isCurrent) {
  Pending p{method,buildUrl(path,query),body,std::move(cb)};
  p.contentType=contentType;p.retryServer=false;p.isCurrent=std::move(isCurrent);
  enqueue(std::move(p));
}

void SpotifyApi::importLookup(const QString &path, const QVariantMap &query, Callback cb,
                              std::function<bool()> current, std::function<void()> sent, bool manual) {
  Pending p{"GET", buildUrl(path, query), {}, std::move(cb)};
  p.retryServer = false;
  p.mass = true;
  p.manual = manual;
  p.isCurrent = std::move(current);
  p.sent = std::move(sent);
  enqueue(std::move(p));
}

void SpotifyApi::setRequestPolicyFile(const QString &path) {
  m_policyFile = path;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly) || file.size() > 65536) return;
  const auto state = QJsonDocument::fromJson(file.readAll()).object();
  file.close(); // O Windows precisa liberar o destino antes da troca atômica na migração.
  const int version = state["version"].toInt();
  if (version != 1 && version != 2) return;
  const QString savedClientHash = state["clientHash"].toString();
  const QString currentHash = computeClientHash(m_auth->clientId());
  if (!savedClientHash.isEmpty() && !currentHash.isEmpty() &&
      savedClientHash != currentHash) {
    m_clientIdHash = currentHash;
    m_limits.clear();
    m_cooldowns.clear();
    saveRequestPolicy();
    expireCooldowns();
    return;
  }
  if (!currentHash.isEmpty())
    m_clientIdHash = currentHash;
  const auto now = QDateTime::currentMSecsSinceEpoch();
  const auto steady = steadyNowMs();
  const QString bootNow = currentBootId();
  bool rewrite = version == 1;
  for (const auto &value : state["limits"].toArray()) {
    const auto item = value.toObject();
    const auto family = item["family"].toString();
    static const QRegularExpression familyPattern("^[A-Z]+ /v1/[A-Za-z_/:]+$");
    if (m_limits.size() >= 64 || !familyPattern.match(family).hasMatch()) continue;
    const QString savedBoot = item["bootId"].toString();
    const qint64 received = item["received"].toInteger();
    const qint64 retry = item["retryAfter"].toInteger(-2);
    const qint64 deadlineVal = item["deadline"].toInteger();
    const qint64 reference = item["monotonic"].toInteger(-1);
    const qint64 baseElapsed = item["baseElapsed"].toInteger(0);
    const qint64 baseWall = item["baseWall"].toInteger(received);
    if (received <= 0 || deadlineVal < received || retry < -1 || reference < 0 ||
        baseElapsed < 0 || baseWall < received) continue;
    const auto duration = retry < 0 ? policy::unknownProbeMs : policy::millis(retry);
    // A v1 não gravava o boot. Uptime de outra inicialização não mede
    // a idade do 429, mesmo quando já ultrapassou o uptime antigo.
    const bool sameBoot = !savedBoot.isEmpty() && savedBoot == bootNow && steady >= reference;
    qint64 elapsed = 0;
    QString nextBoot = savedBoot;
    qint64 nextBaseWall = baseWall, nextBaseElapsed = baseElapsed, nextRef = reference;
    if (!sameBoot) {
      elapsed = qMax(baseElapsed, now - received);
      nextBoot = bootNow;
      nextBaseWall = qMax(received, now);
      nextBaseElapsed = elapsed;
      nextRef = steady;
      rewrite = true;
    } else {
      const qint64 deltaWall = qMax<qint64>(0, now - baseWall);
      const qint64 delta = qMin(deltaWall, steady - reference);
      elapsed = baseElapsed + qMin(delta, std::numeric_limits<qint64>::max() - baseElapsed);
    }
    const auto remaining = duration == std::numeric_limits<qint64>::max() ? duration : qMax<qint64>(0, duration - elapsed);
    if (remaining == 0 && retry >= 0) {
      rewrite = true;
      continue;
    }
    Limit limit{policy::reason(item["reason"].toString()), family, nextBoot, retry,
                received, deadlineVal, nextRef, nextBaseWall, nextBaseElapsed};
    const auto key = limit.reason == "ENDPOINT_LIMIT" ? family : QStringLiteral("*");
    m_limits.insert(key, limit);
    m_cooldowns.insert(key, remaining >= std::numeric_limits<qint64>::max() / 1000000
                                 ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(remaining, Qt::PreciseTimer));
  }
  expireCooldowns();
  if (rewrite)
    saveRequestPolicy();
}

void SpotifyApi::saveRequestPolicy() const {
  if (m_policyFile.isEmpty()) return;
  QJsonArray values;
  for (const auto &limit : m_limits) {
    QJsonObject obj{{"reason", limit.reason}, {"family", limit.family}, {"retryAfter", limit.retryAfter},
                    {"received", limit.received}, {"deadline", limit.deadline}, {"monotonic", limit.monotonic}};
    if (!limit.bootId.isEmpty())
      obj.insert(QStringLiteral("bootId"), limit.bootId);
    if (limit.baseElapsed > 0) {
      obj.insert(QStringLiteral("baseWall"), limit.baseWall);
      obj.insert(QStringLiteral("baseElapsed"), limit.baseElapsed);
    }
    values.append(obj);
  }
  QJsonObject root{{"version", 2}, {"limits", values}};
  if (!m_clientIdHash.isEmpty())
    root.insert(QStringLiteral("clientHash"), m_clientIdHash);
  QSaveFile file(m_policyFile);
  if (!QDir().mkpath(QFileInfo(file.fileName()).absolutePath()) || !file.open(QIODevice::WriteOnly)) return;
  const auto data = QJsonDocument(root).toJson(QJsonDocument::Compact);
  if (file.write(data) == data.size()) file.commit();
}

qint64 SpotifyApi::sessionTtlMs(const QUrl &url) {
  if (url.scheme() != QLatin1String("https") || url.host() != QLatin1String("api.spotify.com"))
    return 0;
  const QString path = url.path();
  // Real-time endpoints, ad-hoc search, and discography (handled by m_catalogPages) are excluded here.
  if (path == QLatin1String("/v1/me/player") || path == QLatin1String("/v1/me/player/queue") ||
      path == QLatin1String("/v1/me/player/devices") || path == QLatin1String("/v1/search"))
    return 0;
  if (path.startsWith(QLatin1String("/v1/artists/")) && path.endsWith(QLatin1String("/albums")))
    return 0;
  if (path == QLatin1String("/v1/me/playlists") || path == QLatin1String("/v1/me/albums") ||
      path == QLatin1String("/v1/me/tracks") || path == QLatin1String("/v1/me/player/recently-played") ||
      path == QLatin1String("/v1/me/library/contains"))
    return 300000;
  if (path == QLatin1String("/v1/me/following"))
    return 600000;
  if (path.startsWith(QLatin1String("/v1/me/top/")))
    return 1800000;
  static const QRegularExpression albumPath(QStringLiteral("^/v1/albums/[A-Za-z0-9]+(/tracks)?$"));
  if (albumPath.match(path).hasMatch())
    return 600000;
  static const QRegularExpression playlistPath(QStringLiteral("^/v1/playlists/[A-Za-z0-9]+(/(items|tracks))?$"));
  if (playlistPath.match(path).hasMatch())
    return 600000;
  static const QRegularExpression artistPath(QStringLiteral("^/v1/artists/[A-Za-z0-9]+$"));
  if (artistPath.match(path).hasMatch())
    return 900000;
  return 0;
}

QJsonDocument SpotifyApi::cachedSession(const QUrl &url, bool allowStale) {
  if (sessionTtlMs(url) <= 0)
    return {};
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  constexpr qint64 kStaleMaxMs = 7LL * 86400000LL;
  for (qsizetype i = 0; i < m_sessionCache.size(); ++i) {
    if (m_sessionCache[i].url != url)
      continue;
    const auto &entry = m_sessionCache[i];
    const qint64 age = now - entry.savedAt;
    if (age < 0 || age > kStaleMaxMs) {
      m_sessionCacheBytes -= entry.bytes;
      m_sessionCache.removeAt(i);
      m_sessionCacheDirty = true;
      return {};
    }
    if (!allowStale && age >= entry.ttlMs)
      return {};
    return entry.doc;
  }
  return {};
}

void SpotifyApi::rememberSession(const QUrl &url, const QJsonDocument &doc,
                                 qint64 rawBytes, int epoch) {
  if (epoch != m_catalogEpoch)
    return;
  const qint64 ttl = sessionTtlMs(url);
  if (ttl <= 0 || rawBytes <= 0 || rawBytes > 131072 || doc.isNull())
    return;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  constexpr qint64 kStaleMaxMs = 7LL * 86400000LL;
  m_sessionCache.removeIf([&](const SessionPage &page) {
    const qint64 age = now - page.savedAt;
    const bool drop = page.url == url || age < 0 || age > kStaleMaxMs;
    if (drop)
      m_sessionCacheBytes -= page.bytes;
    return drop;
  });
  constexpr qint64 kMaxTotalBytes = 2LL * 1024LL * 1024LL;
  while ((m_sessionCache.size() >= 64 || m_sessionCacheBytes + rawBytes > kMaxTotalBytes) &&
         !m_sessionCache.isEmpty()) {
    m_sessionCacheBytes -= m_sessionCache.first().bytes;
    m_sessionCache.removeFirst();
  }
  m_sessionCache.append({url, doc, now, ttl, rawBytes});
  m_sessionCacheBytes += rawBytes;
  m_sessionCacheDirty = true;
  saveSessionCache();
}

void SpotifyApi::invalidateSessionCache(const QByteArray &verb, const QUrl &url) {
  if (verb == "GET" || verb == "HEAD")
    return;
  const QString path = url.path();
  QString playlistPrefix;
  if (path.startsWith(QLatin1String("/v1/playlists/"))) {
    const QStringList parts = path.split('/');
    if (parts.size() > 3 && !parts[3].isEmpty())
      playlistPrefix = QStringLiteral("/v1/playlists/") + parts[3];
  }
  bool changed = false;
  m_sessionCache.removeIf([&](const SessionPage &page) {
    const QString ep = page.url.path();
    bool drop = false;
    if (path.startsWith(QLatin1String("/v1/me/library"))) {
      drop = ep == QLatin1String("/v1/me/library/contains") ||
             ep == QLatin1String("/v1/me/tracks") ||
             ep == QLatin1String("/v1/me/albums") ||
             ep == QLatin1String("/v1/me/following") ||
             ep == QLatin1String("/v1/me/playlists");
    } else if (path == QLatin1String("/v1/me/playlists")) {
      drop = ep == QLatin1String("/v1/me/playlists") ||
             ep == QLatin1String("/v1/me/player/recently-played");
    } else if (!playlistPrefix.isEmpty()) {
      drop = ep == playlistPrefix || ep.startsWith(playlistPrefix + QLatin1Char('/')) ||
             ep == QLatin1String("/v1/me/playlists") ||
             ep == QLatin1String("/v1/me/player/recently-played");
    }
    if (drop) {
      m_sessionCacheBytes -= page.bytes;
      changed = true;
    }
    return drop;
  });
  if (changed) {
    m_sessionCacheDirty = true;
    saveSessionCache();
  }
}

void SpotifyApi::setSessionCacheFile(const QString &path) {
  m_sessionCacheFile = path;
  loadSessionCache();
}

void SpotifyApi::loadSessionCache() {
  if (m_sessionCacheFile.isEmpty())
    return;
  QFile file(m_sessionCacheFile);
  if (!file.open(QIODevice::ReadOnly) || file.size() > 3LL * 1024LL * 1024LL)
    return;
  const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
  if (root["version"].toInt() != 1)
    return;
  m_sessionCache.clear();
  m_sessionCacheBytes = 0;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  constexpr qint64 kStaleMaxMs = 7LL * 86400000LL;
  constexpr qint64 kMaxTotalBytes = 2LL * 1024LL * 1024LL;
  for (const auto &v : root["entries"].toArray()) {
    if (m_sessionCache.size() >= 64)
      break;
    const QJsonObject item = v.toObject();
    const QUrl url(item["url"].toString());
    const qint64 savedAt = item["savedAt"].toInteger();
    const qint64 ttl = sessionTtlMs(url);
    const qint64 age = now - savedAt;
    if (ttl <= 0 || age < 0 || age > kStaleMaxMs)
      continue;
    const QJsonValue payload = item["doc"];
    QJsonDocument doc;
    if (payload.isObject())
      doc = QJsonDocument(payload.toObject());
    else if (payload.isArray())
      doc = QJsonDocument(payload.toArray());
    else
      continue;
    const qint64 bytes = doc.toJson(QJsonDocument::Compact).size();
    if (bytes <= 0 || bytes > 131072 || m_sessionCacheBytes + bytes > kMaxTotalBytes)
      continue;
    m_sessionCache.append({url, doc, savedAt, ttl, bytes});
    m_sessionCacheBytes += bytes;
  }
  m_sessionCacheDirty = false;
}

void SpotifyApi::saveSessionCache() {
  if (m_sessionCacheFile.isEmpty() || !m_sessionCacheDirty)
    return;
  QJsonArray entries;
  for (const auto &page : m_sessionCache) {
    QJsonObject entry{{"url", page.url.toString()}, {"savedAt", page.savedAt}};
    if (page.doc.isObject())
      entry.insert(QStringLiteral("doc"), page.doc.object());
    else if (page.doc.isArray())
      entry.insert(QStringLiteral("doc"), page.doc.array());
    else
      continue;
    entries.append(entry);
  }
  QSaveFile file(m_sessionCacheFile);
  if (!QDir().mkpath(QFileInfo(file.fileName()).absolutePath()) ||
      !file.open(QIODevice::WriteOnly))
    return;
  const QByteArray encoded =
      QJsonDocument(QJsonObject{{"version", 1}, {"entries", entries}})
          .toJson(QJsonDocument::Compact);
  if (file.write(encoded) == encoded.size() && file.commit())
    m_sessionCacheDirty = false;
}

void SpotifyApi::enqueue(Pending p) {
  if(p.url.scheme()!="https"||p.url.host()!="api.spotify.com"||
     !p.url.userInfo().isEmpty()||p.url.port()!=-1||!p.url.path().startsWith("/v1/")) {
    if(p.cb)p.cb(400,{});return;
  }
  if (!m_auth->isAuthenticated()) {
    if (p.cb)
      p.cb(401, {});
    return;
  }
  if (!m_auth->hasValidAccessToken()) {
    m_waiting.append(std::move(p));
    m_auth->refresh();
    return;
  }
  send(std::move(p));
}

void SpotifyApi::flushWaiting(bool tokenOk) {
  const QList<Pending> waiting = std::exchange(m_waiting, {});
  for (const Pending &p : waiting) {
    if (tokenOk)
      send(p);
    else if (p.cb)
      p.cb(401, {});
  }
}

void SpotifyApi::drainRequests() {
  auto priority=[](const Pending &request){
    if(request.url.path().startsWith("/v1/me/player"))return 0;
    return request.verb=="GET"?2:1;
  };
  while (m_foregroundInFlight<4&&!m_foregroundQueue.isEmpty()) {
    const auto next=std::min_element(m_foregroundQueue.begin(),m_foregroundQueue.end(),
        [priority](const Pending &a,const Pending &b){return priority(a)<priority(b);});
    auto request=std::move(*next);
    m_foregroundQueue.erase(next);
    enqueue(std::move(request));
  }
}

QString SpotifyApi::cooldownKey(const Pending &p) const {
  auto parts = p.url.path().split('/');
  // Report only the endpoint family. Paths in telemetry never include IDs or query values.
  if (parts.size() > 3 && QStringList{"artists", "albums", "playlists", "tracks",
      "shows", "episodes", "audiobooks", "chapters", "users"}.contains(parts[2]))
    parts[3] = ":id";
  const QString key = QString::fromLatin1(p.verb) + " " + parts.join('/');
  // Bound memory without evicting an active service wait. Normal app routes
  // fit well below this cap; excess unknown routes share an overflow bucket.
  if (!m_cooldowns.contains(key) && (m_cooldowns.contains("overflow") || m_cooldowns.size() >= 64))
    return "overflow";
  return key;
}

void SpotifyApi::expireCooldowns() {
  const auto previousSize = m_cooldowns.size();
  for (auto it = m_cooldowns.begin(); it != m_cooldowns.end();)
    if (it.value().hasExpired() && m_limits.value(it.key()).retryAfter >= 0) {
      m_limits.remove(it.key()); it = m_cooldowns.erase(it);
    } else ++it;
  if (m_cooldowns.size() != previousSize) saveRequestPolicy();
  const bool active = !m_cooldowns.isEmpty();
  if (active != m_rateLimited) { m_rateLimited = active; emit rateLimitedChanged(); }
}

QString SpotifyApi::blockedKey(const QString &family) const {
  if (!m_cooldowns.contains("*")) return m_cooldowns.contains(family) ? family : QString();
  if (m_cooldowns.contains(family) && !m_cooldowns[family].hasExpired() &&
      (m_cooldowns["*"].hasExpired() || (!m_cooldowns["*"].isForever() &&
       (m_cooldowns[family].isForever() || m_cooldowns[family].remainingTime() > m_cooldowns["*"].remainingTime()))))
    return family;
  return "*";
}

QJsonDocument SpotifyApi::blockReply(const QString &key, bool local) const {
  const auto timer = m_cooldowns.value(key);
  const auto limit = m_limits.value(key, {"UNKNOWN_429", key, QString{}, 0, 0, 0, 0, 0, 0});
  const qint64 remaining = limit.retryAfter < 0 ? -1 : timer.isForever() ? limit.retryAfter : policy::seconds(timer.remainingTime());
  return QJsonDocument(QJsonObject{
      {"retry_after", remaining}, {"retry_after_original", limit.retryAfter},
      {"received_at", limit.received}, {"cooldown_until", limit.retryAfter < 0 ? 0 : limit.deadline},
      {"rate_limit_source", local ? "local" : "spotify"}, {"endpoint_family", limit.family},
      {"retry_allowed", limit.retryAfter < 0 && timer.hasExpired() && !m_massInFlight},
      {"spoken", policy::message(limit.reason, remaining, true)},
      {"error", QJsonObject{{"reason", limit.reason}, {"message", policy::message(limit.reason, remaining)}}}});
}

QVariantMap SpotifyApi::importBlock() {
  expireCooldowns();
  QString key;
  for (const auto *family : {"GET /v1/search","GET /v1/artists/:id/albums","GET /v1/albums/:id/tracks"}) {
    const auto next = blockedKey(family);
    if (!next.isEmpty() && (key.isEmpty() || m_cooldowns[next].isForever() ||
        (!m_cooldowns[key].isForever() && m_cooldowns[next].remainingTime() > m_cooldowns[key].remainingTime()))) key=next;
  }
  return key.isEmpty() ? QVariantMap{} : blockReply(key, true).object().toVariantMap();
}

void SpotifyApi::send(Pending p) {
  if (p.isCurrent && !p.isCurrent()) {
    if (p.notifyCancellation && p.cb)
      p.cb(499, {}); // local cancellation, no HTTP request
    return;
  }
  if (!m_auth->isAuthenticated()) {
    if (p.cb) p.cb(401, {});
    return;
  }
  expireCooldowns();
  const bool discography = p.verb == "GET" &&
      p.url.path().startsWith("/v1/artists/") && p.url.path().endsWith("/albums");
  if (discography) {
    for (const auto &page : m_catalogPages) {
      if (page.url == p.url && !page.expires.hasExpired()) {
        if (p.cb) p.cb(200, page.doc);
        return;
      }
    }
  }
  const bool coalesce = !p.mass && !p.manual && p.verb == "GET" && bool(p.cb) &&
      (discography || sessionTtlMs(p.url) > 0);
  if (coalesce && !discography) {
    const auto cached = cachedSession(p.url, false);
    if (!cached.isNull()) {
      p.cb(200, cached);
      return;
    }
  }
  const QString family = cooldownKey(p);
  const QString blocked = blockedKey(family);
  const bool probe = !blocked.isEmpty() && p.manual && !m_massInFlight &&
      m_limits.value(blocked).retryAfter < 0 && m_cooldowns[blocked].hasExpired();
  if (!blocked.isEmpty() && !probe) {
    if (coalesce) {
      if (discography) {
        for (const auto &page : m_catalogPages) {
          if (page.url == p.url) {
            p.cb(200, page.doc);
            return;
          }
        }
      } else {
        const auto stale = cachedSession(p.url, true);
        if (!stale.isNull()) {
          p.cb(200, stale);
          return;
        }
      }
    }
    if (p.cb) p.cb(429, blockReply(blocked, true));
    return;
  }
  const QString requestKey = coalesce ? p.url.toString() : QString();
  if (coalesce) {
    auto it = m_inFlightGets.find(requestKey);
    if (it != m_inFlightGets.end()) {
      it.value().append(std::move(p));
      return;
    }
  }
  if (!p.mass && m_foregroundInFlight >= 4) {
    if (m_foregroundQueue.size() < 64) {
      m_foregroundQueue.append(std::move(p));
    } else if (p.cb) {
      p.cb(503, {});
    }
    return;
  }
  const auto now = m_policyClock.elapsed();
  while (!m_starts.isEmpty() && now - m_starts.first() >= policy::windowMs) m_starts.removeFirst();
  if (p.mass && (m_massInFlight || m_foregroundInFlight || m_starts.size() >= policy::massPerWindow)) {
    const auto wait = m_massInFlight || m_foregroundInFlight ? 250 : policy::windowMs - (now - m_starts.first());
    QTimer::singleShot(int(wait) + QRandomGenerator::global()->bounded(50, 250), Qt::PreciseTimer, this,
                       [this, p]() mutable { enqueue(std::move(p)); });
    return;
  }
  if (coalesce)
    m_inFlightGets.insert(requestKey, {});
  if (p.mass) m_massInFlight = true; else ++m_foregroundInFlight;
  m_starts.append(now);
  if (m_starts.size() > policy::massPerWindow) m_starts.removeFirst();
  if (p.sent) p.sent();
  QNetworkRequest req(p.url);
  req.setRawHeader("Authorization",
                   "Bearer " + m_auth->accessToken().toLatin1());
  req.setRawHeader("Accept", "application/json");
  if (!p.body.isEmpty())
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QString::fromLatin1(p.contentType));
  req.setTransferTimeout(20000);

  QNetworkReply *reply = nullptr;
  if (p.verb == "GET")
    reply = m_nam->get(req);
  else
    reply = m_nam->sendCustomRequest(req, p.verb, p.body);
  setReplyDeadline(reply, m_requestDeadlineMs);

  p.attempts++;
  const int catalogEpoch = m_catalogEpoch;
  connect(reply, &QNetworkReply::finished, this, [this, reply, p, catalogEpoch, family, blocked, probe, requestKey, coalesce, discography]() mutable {
    reply->deleteLater();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    if (p.mass) m_massInFlight = false; else --m_foregroundInFlight;
    if (!m_foregroundQueue.isEmpty()) QTimer::singleShot(0,this,&SpotifyApi::drainRequests);
    QList<Pending> waiters = requestKey.isEmpty() ? QList<Pending>{} : m_inFlightGets.take(requestKey);
    auto finishAll = [&](int code, const QJsonDocument &doc) {
      if (p.cb) p.cb(code, doc);
      for (const auto &w : waiters)
        if (w.cb && (!w.isCurrent || w.isCurrent())) w.cb(code, doc);
    };
    if (probe && status != 429 && m_limits.contains(blocked) && m_limits[blocked].retryAfter < 0) {
      if (status >= 200 && status < 300) { m_cooldowns.remove(blocked); m_limits.remove(blocked); }
      else {
        auto &limit = m_limits[blocked];
        limit.received = QDateTime::currentMSecsSinceEpoch();
        limit.deadline = policy::deadline(limit.received, policy::unknownProbeMs);
        limit.monotonic = steadyNowMs();
        limit.bootId = currentBootId();
        limit.baseWall = limit.received;
        limit.baseElapsed = 0;
        m_cooldowns.insert(blocked, QDeadlineTimer(policy::unknownProbeMs, Qt::PreciseTimer));
      }
      saveRequestPolicy();
      expireCooldowns();
    }
    const bool cancelled = p.notifyCancellation && p.isCurrent && !p.isCurrent();
    if (cancelled && status != 429) {
      if (p.cb)
        p.cb(499, {});
      for (const auto &w : waiters)
        if (w.cb && (!w.isCurrent || w.isCurrent())) w.cb(499, {});
      return; // an obsolete volume must not enter token/backoff retry queues
    }
    if (status == 401 && p.attempts < 2) {
      // token expirou antes do previsto: renova e repete
      m_waiting.append(p);
      for (auto &w : waiters) {
        if (!w.isCurrent || w.isCurrent()) {
          w.attempts = p.attempts;
          m_waiting.append(w);
        }
      }
      m_auth->refresh();
      return;
    }
    if (status == 429) {
      const auto received = QDateTime::currentMSecsSinceEpoch();
      const auto retryAfter = policy::retryAfter(reply->rawHeader("Retry-After"), reply->rawHeader("Date"), received);
      const auto delay = retryAfter < 0 ? policy::unknownProbeMs : policy::millis(retryAfter);
      const auto wire = QJsonDocument::fromJson(data).object()["error"].toObject();
      const auto reason = policy::reason(wire["reason"].toString());
      expireCooldowns();
      const QString key = reason == "ENDPOINT_LIMIT" && m_cooldowns.size() < 64 ? family : QStringLiteral("*");
      const auto previous = m_cooldowns.constFind(key);
      bool updated = false;
      if (previous == m_cooldowns.cend() || (!previous.value().isForever() && delay >= previous.value().remainingTime())) {
        m_cooldowns.insert(key, delay >= std::numeric_limits<qint64>::max() / 1000000
                                ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(delay, Qt::PreciseTimer));
        m_limits.insert(key, {reason, family, currentBootId(), retryAfter, received,
                              policy::deadline(received, delay), steadyNowMs(), received, 0});
        saveRequestPolicy();
        updated = true;
      }
      if (!m_rateLimited || updated) {
        m_rateLimited = true;
        emit rateLimitedChanged();
      }
      if (cancelled) { if (p.cb) p.cb(499, {}); return; }
      if (coalesce && !discography) {
        const auto stale = cachedSession(p.url, true);
        if (!stale.isNull()) {
          finishAll(200, stale);
          return;
        }
      }
      if (!p.mass && reason != "QUOTA_EXCEEDED" && retryAfter >= 0 && retryAfter <= 30 && p.attempts < 3) {
        for (auto &w : waiters) w.attempts = p.attempts;
        auto batch = waiters;
        batch.prepend(p);
        QTimer::singleShot(int(qMax<qint64>(1000, delay)) + QRandomGenerator::global()->bounded(100,350), Qt::PreciseTimer, this,
                         [this, batch]() mutable { for (auto &item : batch) enqueue(std::move(item)); });
      } else {
        finishAll(429, blockReply(key, false));
      }
      return;
    }
    if (p.retryServer && (status == 502 || status == 503) && p.attempts < 3) {
      for (auto &w : waiters) w.attempts = p.attempts;
      auto batch = waiters;
      batch.prepend(p);
      QTimer::singleShot(800 * p.attempts, this,
                         [this, batch]() mutable { for (auto &item : batch) send(std::move(item)); });
      return;
    }

    if (status == 401)
      emit unauthorized();
    if (status >= 400 || status == 0) {
      qCWarning(lcApi, "%s -> %d", qPrintable(family), status);
    } else {
      qCDebug(lcApi, "%s -> %d", qPrintable(family), status);
    }

    const auto doc = data.isEmpty() ? QJsonDocument() : QJsonDocument::fromJson(data);
    if (status >= 200 && status < 300)
      invalidateSessionCache(p.verb, p.url);
    if (status == 200 && catalogEpoch == m_catalogEpoch && p.verb == "GET") {
      if (discography && data.size() <= 131072 && doc.object()["items"].isArray()) {
        m_catalogPages.removeIf([&](const CatalogPage &page) { return page.url == p.url || page.expires.hasExpired(); });
        if (m_catalogPages.size() >= 32) m_catalogPages.removeFirst();
        m_catalogPages.append({p.url, doc, QDeadlineTimer(600000)});
      } else {
        rememberSession(p.url, doc, data.size(), catalogEpoch);
      }
    }
    finishAll(status, doc);
  });
}
