#include "SpotifyApi.h"
#include "AuthManager.h"
#include "NetworkDeadline.h"
#include "SpotifyRequestPolicy.h"

#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>
#include <utility>
#include <limits>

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
  connect(m_auth, &AuthManager::tokenRefreshed, this,
          &SpotifyApi::flushWaiting);
  connect(m_auth, &AuthManager::authenticatedChanged, this,
          [this] { ++m_catalogEpoch; m_catalogPages.clear(); });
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
  if (!file.open(QIODevice::ReadOnly) || file.size() > 32768) return;
  const auto state = QJsonDocument::fromJson(file.readAll()).object();
  if (state["version"].toInt() != 1) return;
  const auto now = QDateTime::currentMSecsSinceEpoch();
  const auto steady = m_policyClock.msecsSinceReference()+m_policyClock.elapsed();
  for (const auto &value : state["limits"].toArray()) {
    const auto item = value.toObject();
    const auto family = item["family"].toString();
    static const QRegularExpression familyPattern("^[A-Z]+ /v1/[A-Za-z_/:]+$");
    if (m_limits.size() >= 64 || !familyPattern.match(family).hasMatch()) continue;
    const Limit limit{policy::reason(item["reason"].toString()), family, item["retryAfter"].toInteger(-2),
                     item["received"].toInteger(), item["deadline"].toInteger(), item["monotonic"].toInteger(-1)};
    if (limit.received <= 0 || limit.deadline < limit.received || limit.retryAfter < -1 || limit.monotonic < 0) continue;
    const auto duration = limit.retryAfter < 0 ? policy::unknownProbeMs : policy::millis(limit.retryAfter);
    auto elapsed = qMax<qint64>(0, now - limit.received);
    if (steady >= limit.monotonic) elapsed = qMin(elapsed, steady - limit.monotonic);
    const auto remaining = duration == std::numeric_limits<qint64>::max() ? duration : qMax<qint64>(0, duration - elapsed);
    if (remaining == 0 && limit.retryAfter >= 0) continue;
    const auto key = limit.reason == "ENDPOINT_LIMIT" ? family : QStringLiteral("*");
    m_limits.insert(key, limit);
    m_cooldowns.insert(key, remaining >= std::numeric_limits<qint64>::max() / 1000000
                                 ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(remaining, Qt::PreciseTimer));
  }
  expireCooldowns();
}

void SpotifyApi::saveRequestPolicy() const {
  if (m_policyFile.isEmpty()) return;
  QJsonArray values;
  for (const auto &limit : m_limits)
    values.append(QJsonObject{{"reason", limit.reason}, {"family", limit.family}, {"retryAfter", limit.retryAfter},
                              {"received", limit.received}, {"deadline", limit.deadline}, {"monotonic",limit.monotonic}});
  QSaveFile file(m_policyFile);
  if (!QDir().mkpath(QFileInfo(file.fileName()).absolutePath()) || !file.open(QIODevice::WriteOnly)) return;
  const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"limits", values}}).toJson(QJsonDocument::Compact);
  if (file.write(data) == data.size()) file.commit();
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
  for (auto it = m_cooldowns.begin(); it != m_cooldowns.end();)
    if (it.value().hasExpired() && m_limits.value(it.key()).retryAfter >= 0) {
      m_limits.remove(it.key()); it = m_cooldowns.erase(it);
    } else ++it;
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
  const auto limit = m_limits.value(key, {"UNKNOWN_429", key, 0, 0, 0, 0});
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
  const QString family = cooldownKey(p);
  const QString blocked = blockedKey(family);
  const bool probe = !blocked.isEmpty() && p.manual && !m_massInFlight &&
      m_limits.value(blocked).retryAfter < 0 && m_cooldowns[blocked].hasExpired();
  if (!blocked.isEmpty() && !probe) {
    if (p.cb) p.cb(429, blockReply(blocked, true));
    return;
  }
  if (!p.mass && m_foregroundInFlight >= 4) {
    if (m_foregroundQueue.size() < 64) m_foregroundQueue.append(std::move(p));
    else if (p.cb) p.cb(503, {});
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
  connect(reply, &QNetworkReply::finished, this, [this, reply, p, catalogEpoch, family, blocked, probe]() mutable {
    reply->deleteLater();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    if (p.mass) m_massInFlight = false; else --m_foregroundInFlight;
    if (!m_foregroundQueue.isEmpty()) QTimer::singleShot(0,this,&SpotifyApi::drainRequests);
    if (probe && status != 429 && m_limits.contains(blocked) && m_limits[blocked].retryAfter < 0) {
      if (status >= 200 && status < 300) { m_cooldowns.remove(blocked); m_limits.remove(blocked); }
      else {
        auto &limit = m_limits[blocked];
        limit.received = QDateTime::currentMSecsSinceEpoch();
        limit.deadline = policy::deadline(limit.received, policy::unknownProbeMs);
        limit.monotonic = m_policyClock.msecsSinceReference()+m_policyClock.elapsed();
        m_cooldowns.insert(blocked, QDeadlineTimer(policy::unknownProbeMs, Qt::PreciseTimer));
      }
      saveRequestPolicy();
      expireCooldowns();
    }
    const bool cancelled = p.notifyCancellation && p.isCurrent && !p.isCurrent();
    if (cancelled && status != 429) {
      if (p.cb)
        p.cb(499, {});
      return; // an obsolete volume must not enter token/backoff retry queues
    }
    if (status == 401 && p.attempts < 2) {
      // token expirou antes do previsto: renova e repete
      m_waiting.append(p);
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
      if (previous == m_cooldowns.cend() || (!previous.value().isForever() && delay >= previous.value().remainingTime())) {
        m_cooldowns.insert(key, delay >= std::numeric_limits<qint64>::max() / 1000000
                                ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(delay, Qt::PreciseTimer));
        m_limits.insert(key, {reason, family, retryAfter, received, policy::deadline(received, delay),
                              m_policyClock.msecsSinceReference()+m_policyClock.elapsed()});
        saveRequestPolicy();
      }
      if (!m_rateLimited) {
        m_rateLimited = true;
        emit rateLimitedChanged();
      }
      if (cancelled) { if (p.cb) p.cb(499, {}); return; }
      if (!p.mass && reason != "QUOTA_EXCEEDED" && retryAfter >= 0 && retryAfter <= 30 && p.attempts < 3) {
        QTimer::singleShot(int(qMax<qint64>(1000, delay)) + QRandomGenerator::global()->bounded(100,350), Qt::PreciseTimer, this,
                         [this, p]() mutable { enqueue(std::move(p)); });
      } else if (p.cb) {
        p.cb(429, blockReply(key, false));
      }
      return;
    }
    if (p.retryServer && (status == 502 || status == 503) && p.attempts < 3) {
      QTimer::singleShot(800 * p.attempts, this,
                         [this, p]() mutable { send(std::move(p)); });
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
    if (status == 200 && catalogEpoch == m_catalogEpoch && p.verb == "GET" && p.url.path().startsWith("/v1/artists/") &&
        p.url.path().endsWith("/albums") && data.size() <= 131072 && doc.object()["items"].isArray()) {
      m_catalogPages.removeIf([&](const CatalogPage &page) { return page.url == p.url || page.expires.hasExpired(); });
      if (m_catalogPages.size() >= 32) m_catalogPages.removeFirst();
      m_catalogPages.append({p.url, doc, QDeadlineTimer(600000)});
    }
    if (p.cb) p.cb(status, doc);
  });
}
