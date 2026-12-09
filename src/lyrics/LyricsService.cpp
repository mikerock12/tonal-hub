#include "lyrics/LyricsService.h"

#include "LyricsProviders.h"
#include "TokenStore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <map>

Q_LOGGING_CATEGORY(lcLyricsEngine, "tonal.lyrics.engine", QtInfoMsg)

namespace tonal::lyrics::service {

namespace eng = tonal::lyrics::engine;

namespace {

constexpr qint64 kMaxReplyBytes = 1024 * 1024;
constexpr int kMemoryCacheEntries = 64;
constexpr int kDiskCacheEntries = 300;

std::string utf8(const QString &s) { return s.toStdString(); }
QString qs(const std::string &s) { return QString::fromStdString(s); }

QSettings settings() { return QSettings(QSettings::UserScope, QCoreApplication::organizationName(), QStringLiteral("Lyrics")); }

QString secretName(const QString &id) {
    const QString org = QCoreApplication::organizationName();
    // Testes e smoke tests usam outra organização: nunca tocam nas chaves reais do usuário.
    return org == QLatin1String("Tonal") ? QStringLiteral("lyrics-") + id : org + QStringLiteral("-lyrics-") + id;
}

QString userAgent() {
    const QString ver = QCoreApplication::applicationVersion();
    return QStringLiteral("TonalHub/%1 (https://github.com/mikerock12/tonal-hub)").arg(ver.isEmpty() ? QStringLiteral("0.25.0") : ver);
}

// Executa um pedido descrito pelo núcleo. Só hosts da lista do provedor; sem redirecionamento;
// corpo limitado a 1 MiB.
void send(QNetworkAccessManager *nam, QObject *context, const eng::HttpRequest &r,
          std::function<void(int status, const QByteArray &retryAfter, const QByteArray &body)> done) {
    const QUrl url(qs(r.url));
    const eng::ProviderInfo *info = eng::findProvider(r.providerId);
    if (!nam || !url.isValid() || url.scheme() != QLatin1String("https") || !info || !eng::hostAllowed(*info, utf8(url.host()))) {
        qCWarning(lcLyricsEngine).noquote() << "pedido recusado:" << qs(r.providerId) << "host fora da lista";
        if (context) QTimer::singleShot(0, context, [done] { done(0, {}, {}); });
        return;
    }
    auto fire = [nam, context, r, url, done] {
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
        for (const auto &[k, v] : r.headers) req.setRawHeader(QByteArray::fromStdString(k), QByteArray::fromStdString(v));
        req.setTransferTimeout(std::max(1000, r.timeoutMs));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        // Sem cookies: o NetEase devolve resultados genéricos a quem reenvia o cookie NMTID do primeiro
        // pedido, e nenhuma fonte de letra ou tradução precisa de sessão (também evita rastreio).
        req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        if (url.host() == QLatin1String("translate.googleapis.com")) req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        QNetworkReply *reply = r.method == "POST" ? nam->post(req, QByteArray::fromStdString(r.body)) : nam->get(req);
        QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
            if (received > kMaxReplyBytes) reply->abort();
        });
        const QString provider = qs(r.providerId);
        QObject::connect(reply, &QNetworkReply::finished, context, [reply, done, provider] {
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray retryAfter = reply->rawHeader("Retry-After");
            QByteArray body = reply->read(kMaxReplyBytes + 1);
            qCDebug(lcLyricsEngine).noquote() << provider << "->" << status;
            if (body.size() > kMaxReplyBytes) { done(0, {}, {}); return; }
            done(status, retryAfter, body);
        });
    };
    if (r.delayBeforeMs > 0) QTimer::singleShot(r.delayBeforeMs, context, fire);
    else fire();
}

// ------------------------------------------------------------------ busca
struct LookupRunner : std::enable_shared_from_this<LookupRunner> {
    QNetworkAccessManager *nam = nullptr;
    QPointer<QObject> context;
    std::unique_ptr<eng::LyricsLookup> lookup;
    tonal::lyrics::Query query;
    tonal::lyrics::ProviderConfig legacy;
    Alive alive;
    std::function<void(const QString &)> onStatus;
    std::function<void(const eng::LookupResult &)> onDone;
    QElapsedTimer clock;
    int budgetMs = 8000; // meta da especificação: até 8 s por faixa somando todas as fontes
    bool finished = false;

    bool live() const { return !finished && context && (!alive || alive()); }
    void finish() {
        if (finished) return;
        finished = true;
        if (onDone) onDone(lookup->result());
    }
    /** Limite rígido: ao fim do orçamento a busca termina com o que tiver, mesmo com um pedido em voo
     *  (a resposta atrasada é ignorada e a cascata herdada para no próximo passo). */
    void start() {
        clock.start();
        auto self = shared_from_this();
        if (context)
            QTimer::singleShot(budgetMs, context.data(), [self] {
                if (self->finished) return;
                self->lookup->expire("time_budget");
                self->finish();
            });
        step();
    }
    void step() {
        if (!live()) return;
        if (clock.isValid() && clock.elapsed() > budgetMs) lookup->expire("time_budget");
        auto req = lookup->next();
        if (!req) {
            if (lookup->done()) finish();
            return;
        }
        auto self = shared_from_this();
        if (req->method == "LEGACY") {
            tonal::lyrics::fetchAlternativeLyrics(nam, query, legacy, [self] { return self->live(); },
                [self](const QString &s) { if (self->onStatus && !self->finished) self->onStatus(s); },
                [self](const tonal::lyrics::LyricMatch &m, bool netError) {
                    if (self->finished) return;
                    self->lookup->consumeLegacy(m.found, m.instrumental, utf8(m.providerId), utf8(m.providerLabel),
                                                utf8(m.syncedLyrics), utf8(m.plainLyrics), netError);
                    self->step();
                });
            return;
        }
        if (onStatus) {
            const eng::ProviderInfo *info = eng::findProvider(req->providerId);
            onStatus(QStringLiteral("Buscando letra • %1…").arg(info ? qs(std::string(info->label)) : qs(req->providerId)));
        }
        send(nam, context, *req, [self](int status, const QByteArray &retryAfter, const QByteArray &body) {
            if (self->finished) return;
            self->lookup->consume(status, retryAfter.toStdString(), std::string_view(body.constData(), size_t(body.size())));
            self->step();
        });
    }
};

// ------------------------------------------------------------------ tradução
std::map<std::string, eng::CircuitBreaker> &breakers() { static std::map<std::string, eng::CircuitBreaker> b; return b; }
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

struct CacheEntry { eng::Translation translation; qint64 expiresAt = 0; };
QHash<QString, CacheEntry> &memoryCache() { static QHash<QString, CacheEntry> c; return c; }
QStringList &memoryOrder() { static QStringList o; return o; }

QString cacheDir() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    return base.isEmpty() ? QString() : base + QLatin1Char('/') + QCoreApplication::organizationName() + QStringLiteral("/lyrics-translations");
}

void rememberMemory(const QString &key, const eng::Translation &t, qint64 expiresAt) {
    if (!memoryCache().contains(key)) {
        memoryOrder().append(key);
        while (memoryOrder().size() > kMemoryCacheEntries) memoryCache().remove(memoryOrder().takeFirst());
    }
    memoryCache().insert(key, {t, expiresAt});
}

std::optional<eng::Translation> cached(const QString &key, bool disk) {
    const auto it = memoryCache().constFind(key);
    if (it != memoryCache().constEnd()) {
        if (it->expiresAt > nowMs()) return it->translation;
        memoryCache().remove(key);
    }
    if (!disk || cacheDir().isEmpty()) return std::nullopt;
    QFile f(cacheDir() + QLatin1Char('/') + key + QStringLiteral(".json"));
    if (!f.open(QIODevice::ReadOnly) || f.size() > 2 * kMaxReplyBytes) return std::nullopt;
    const QByteArray raw = f.readAll();
    f.close();
    const auto doc = tonal::lyrics::json::parse(std::string_view(raw.constData(), size_t(raw.size())));
    if (!doc || (*doc)["v"].num() != 1) return std::nullopt;
    const qint64 expires = qint64((*doc)["expiresAt"].num());
    if (expires <= nowMs()) { QFile::remove(f.fileName()); return std::nullopt; }
    auto t = eng::parseTranslation(tonal::lyrics::json::serialize((*doc)["translation"]));
    if (!t) return std::nullopt;
    rememberMemory(key, *t, expires);
    return t;
}

void store(const QString &key, const eng::Translation &t, bool disk, qint64 ttlMs) {
    const qint64 expires = nowMs() + ttlMs;
    rememberMemory(key, t, expires);
    if (!disk || ttlMs <= 0 || cacheDir().isEmpty()) return;
    QDir().mkpath(cacheDir());
    const auto translation = tonal::lyrics::json::parse(eng::serializeTranslation(t));
    if (!translation) return;
    tonal::lyrics::json::Value v = tonal::lyrics::json::Value::object();
    v.set("v", tonal::lyrics::json::Value::of(1)).set("expiresAt", tonal::lyrics::json::Value::of(static_cast<std::int64_t>(expires))).set("translation", *translation);
    QSaveFile f(cacheDir() + QLatin1Char('/') + key + QStringLiteral(".json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    const std::string data = tonal::lyrics::json::serialize(v);
    f.write(data.data(), qint64(data.size()));
    f.commit();
    // Limite de arquivos: remove os mais antigos (cache descartável, fora do backup).
    QDir dir(cacheDir());
    const auto files = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time);
    for (qsizetype i = kDiskCacheEntries; i < files.size(); ++i) QFile::remove(files.at(i).absoluteFilePath());
}

void recordMyMemory(const eng::Translation &t); // cota diária do MyMemory (definida abaixo)

struct ChainRunner : std::enable_shared_from_this<ChainRunner> {
    QNetworkAccessManager *nam = nullptr;
    QPointer<QObject> context;
    std::unique_ptr<eng::TranslationChain> chain;
    eng::RightsPolicy rights;
    QElapsedTimer clock;
    Alive alive;
    std::function<void(const QString &)> onStatus;
    std::function<void(const eng::Translation &)> onDone;
    QString cacheKey;
    bool diskCache = false;
    qint64 ttlMs = 0;

    bool live() const { return context && (!alive || alive()); }
    void step() {
        if (!live()) return;
        auto req = chain->next(clock.elapsed());
        if (!req) {
            const eng::Translation &t = chain->result();
            qCInfo(lcLyricsEngine).noquote() << "tradução:" << qs(t.status) << qs(t.providerId) << "tentativas" << int(t.attempts.size());
            recordMyMemory(t);
            if (t.status == "ready") store(cacheKey, t, diskCache, ttlMs);
            onDone(t);
            return;
        }
        const eng::ProviderInfo *info = eng::findProvider(req->providerId);
        if (onStatus) onStatus(QStringLiteral("Traduzindo para pt-BR • %1").arg(info ? qs(std::string(info->label)) : qs(req->providerId)));
        auto self = shared_from_this();
        const std::string provider = req->providerId;
        send(nam, context, *req, [self, provider](int status, const QByteArray &retryAfter, const QByteArray &body) {
            self->chain->consume(status, retryAfter.toStdString(), std::string_view(body.constData(), size_t(body.size())));
            const eng::HttpOutcome o = self->chain->lastOutcome();
            if (o.kind == eng::HttpOutcome::Kind::Ok) breakers()[provider].success();
            else if (!(provider == "mymemory" && o.kind == eng::HttpOutcome::Kind::Quota)) breakers()[provider].failure(o, nowMs());
            if (o.kind != eng::HttpOutcome::Kind::Ok) qCInfo(lcLyricsEngine).noquote() << qs(provider) << "->" << status << qs(std::string(eng::outcomeId(o.kind)));
            self->step();
        });
    }
};

// Cota diária do MyMemory (5.000 caracteres por dia, anônima). Conta por dia UTC; quando o serviço
// responde que a cota acabou, o saldo do dia vai a zero e a cadeia usa o Google até o dia virar.
constexpr int kMyMemoryDaily = 5000;
QString utcDay() { return QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate); }

void recordMyMemory(const eng::Translation &t) {
    const auto sent = eng::charsSentTo(t, "mymemory");
    const bool exhausted = eng::myMemoryQuotaHit(t);
    if (!sent && !exhausted) return;
    QSettings s = settings();
    const QString day = utcDay();
    int used = s.value(QStringLiteral("translation/mymemory/day")).toString() == day ? s.value(QStringLiteral("translation/mymemory/used")).toInt() : 0;
    used = exhausted ? kMyMemoryDaily : std::min(kMyMemoryDaily, used + int(sent));
    s.setValue(QStringLiteral("translation/mymemory/day"), day);
    s.setValue(QStringLiteral("translation/mymemory/used"), used);
}

} // namespace

engine::TrackIdentity identity(const LyricsTrack &t) {
    engine::TrackIdentity id;
    id.title = utf8(t.title.left(300));
    id.artist = utf8(t.artist.left(300));
    id.album = utf8(t.album.left(300));
    id.isrc = utf8(t.isrc.left(20));
    id.releaseDate = utf8(t.releaseDate.left(10));
    id.durationMs = t.durationMs;
    for (const auto &a : t.artists.mid(0, 16)) id.artists.push_back(utf8(a));
    return id;
}

const engine::AliasTable &aliases() {
    static const engine::AliasTable table = [] {
        QFile f(QStringLiteral(":/companion/resources/lyrics/aliases.json"));
        if (!f.open(QIODevice::ReadOnly)) return engine::AliasTable{};
        const QByteArray raw = f.readAll();
        return engine::parseAliasTable(std::string_view(raw.constData(), size_t(raw.size())));
    }();
    return table;
}

namespace {
engine::LookupConfig lookupConfig(const ProviderConfig &config) {
    engine::LookupConfig cfg;
    cfg.lrclib = config.lrclib;
    cfg.unison = config.unison;
    cfg.netease = config.netease;
    cfg.qqmusic = config.qqmusic;
    cfg.karalyr = config.karalyr;
    cfg.legacy = config.kugou || config.migu || config.lyricsovh;
    cfg.userAgent = utf8(userAgent());
    return cfg;
}
} // namespace

void lookup(QNetworkAccessManager *nam, QObject *context, const LyricsTrack &track, const ProviderConfig &config, Alive alive,
            std::function<void(const QString &)> onStatus, std::function<void(const engine::LookupResult &)> onDone) {
    auto runner = std::make_shared<LookupRunner>();
    runner->nam = nam;
    runner->context = context;
    runner->lookup = std::make_unique<engine::LyricsLookup>(identity(track), aliases(), lookupConfig(config));
    runner->query.title = track.title;
    runner->query.artist = track.artist;
    runner->query.album = track.album;
    runner->query.durationMs = track.durationMs;
    runner->legacy = config;
    runner->legacy.localSidecar = false; // arquivos locais são lidos antes, pelo chamador
    runner->legacy.lrclib = false;       // LRCLIB, NetEase e QQ Music já passaram pelo motor
    runner->legacy.netease = false;
    runner->legacy.qqmusic = false;
    runner->alive = std::move(alive);
    runner->onStatus = std::move(onStatus);
    runner->onDone = std::move(onDone);
    runner->start();
}

QVariantMap lookupInfo(const engine::LookupResult &r) {
    return {{"providerId", qs(r.providerId)}, {"label", qs(eng::attributionText(r))}, {"sourceUrl", qs(r.sourceUrl)},
            {"contributor", qs(r.contributor)}, {"contributorUrl", qs(r.contributorUrl)}, {"matchedBy", qs(r.matchedBy)},
            {"status", qs(r.status)}, {"detail", qs(r.detail)}, {"attempts", [&] { QStringList a; for (const auto &x : r.attempts) a << qs(x); return a; }()}};
}

QString viewMode() {
    QSettings s = settings();
    const QString stored = s.value(QStringLiteral("viewMode")).toString();
    int legacy = -1;
    if (stored.isEmpty()) {
        // Antes da 0.24.0 a tradução automática começava ligada e não era salva: quem já usava o app
        // via original + tradução. Instalação nova começa só no original.
        QSettings app;
        legacy = app.allKeys().isEmpty() ? -1 : 1;
    }
    const QString mode = qs(std::string(engine::viewModeId(engine::migrateViewMode(utf8(stored), legacy))));
    if (mode != stored) s.setValue(QStringLiteral("viewMode"), mode);
    return mode;
}

void setViewMode(const QString &mode) {
    if (!engine::parseViewMode(utf8(mode))) return;
    settings().setValue(QStringLiteral("viewMode"), mode);
}

QString manualTranslationProvider() {
    const QString id = settings().value(QStringLiteral("translation/manual")).toString();
    const auto *info = engine::findProvider(utf8(id));
    return info && info->role == engine::Role::Translation && info->implemented ? id : QString();
}

void setManualTranslationProvider(const QString &id) {
    const auto *info = engine::findProvider(utf8(id));
    settings().setValue(QStringLiteral("translation/manual"), info && info->role == engine::Role::Translation ? id : QString());
}

void purgeRemovedProviders() {
    QSettings s = settings();
    if (s.value(QStringLiteral("purgedRemovedProviders0250")).toBool()) return;
    // Só as chaves de letras/tradução da 0.24.0; nada mais do cofre é tocado.
    for (const char *id : {"openai", "anthropic", "gemini", "deepl", "google_cloud"}) {
        const QString qid = QLatin1String(id);
        TokenStore::deleteSecret(secretName(qid));
        s.remove(QStringLiteral("translation/%1").arg(qid));
    }
    const QString manual = s.value(QStringLiteral("translation/manual")).toString();
    if (!manual.isEmpty() && !engine::findProvider(utf8(manual))) s.remove(QStringLiteral("translation/manual"));
    s.setValue(QStringLiteral("purgedRemovedProviders0250"), true);
}

int myMemoryCharsLeft() {
    QSettings s = settings();
    if (s.value(QStringLiteral("translation/mymemory/day")).toString() != utcDay()) return kMyMemoryDaily;
    return std::max(0, kMyMemoryDaily - s.value(QStringLiteral("translation/mymemory/used")).toInt());
}

QVariantList translationProviders() {
    purgeRemovedProviders();
    QSettings s = settings();
    QVariantList out;
    for (const auto &p : engine::providerRegistry()) {
        if (p.role != engine::Role::Translation) continue;
        const QString id = qs(std::string(p.id));
        const bool enabled = s.value(QStringLiteral("translation/%1/enabled").arg(id), p.implemented).toBool();
        const auto breaker = breakers().find(std::string(p.id));
        const bool degraded = breaker != breakers().end() && breaker->second.isOpen(nowMs());
        QVariantMap row{
            {"id", id}, {"label", qs(std::string(p.label))}, {"kind", qs(std::string(p.kind))},
            {"implemented", p.implemented}, {"unofficial", p.unofficial}, {"enabled", enabled},
            {"docsUrl", qs(std::string(p.docsUrl))}, {"note", qs(std::string(p.note))},
            {"activation", qs(std::string(engine::activationId(engine::activationOf(p, enabled, true, degraded))))},
        };
        if (id == QLatin1String("mymemory")) {
            const int left = myMemoryCharsLeft();
            row.insert(QStringLiteral("quotaLeft"), left);
            row.insert(QStringLiteral("quotaText"), left > 0 ? QStringLiteral("Cota gratuita de hoje: cerca de %1 de %2 caracteres").arg(left).arg(kMyMemoryDaily)
                                                             : QStringLiteral("Cota gratuita de hoje esgotada: o Google Tradutor assume até a cota renovar"));
        }
        out.append(row);
    }
    return out;
}

void setTranslationProvider(const QString &id, bool enabled) {
    const auto *info = engine::findProvider(utf8(id));
    if (!info || info->role != engine::Role::Translation || !info->implemented) return;
    settings().setValue(QStringLiteral("translation/%1/enabled").arg(id), enabled);
    breakers()[utf8(id)].reset();
}

QVariantList lyricSourceRegistry(const ProviderConfig &config) {
    const QVariantMap enabled = config.toVariantMap();
    QVariantList out;
    for (const auto &p : engine::providerRegistry()) {
        if (p.role != engine::Role::Lyrics) continue;
        const QString id = qs(std::string(p.id));
        const QString key = id == QLatin1String("local") ? QStringLiteral("localSidecar") : id;
        const bool on = p.implemented && enabled.value(key, true).toBool();
        out.append(QVariantMap{{"id", id}, {"key", key}, {"label", qs(std::string(p.label))}, {"kind", qs(std::string(p.kind))},
                               {"implemented", p.implemented}, {"unofficial", p.unofficial}, {"enabled", on},
                               {"activation", qs(std::string(engine::activationId(engine::activationOf(p, on, true, false))))},
                               {"docsUrl", qs(std::string(p.docsUrl))}, {"note", qs(std::string(p.note))},
                               {"attribution", qs(std::string(p.attribution))}});
    }
    return out;
}

void translate(QNetworkAccessManager *nam, QObject *context, const std::vector<engine::Line> &lines, const TranslateOptions &options,
               Alive alive, std::function<void(const QString &)> onStatus, std::function<void(const engine::Translation &)> onDone) {
    purgeRemovedProviders();
    QSettings s = settings();
    engine::ChainConfig cfg;
    cfg.userAgent = utf8(userAgent());
    cfg.title = utf8(options.title);
    cfg.artist = utf8(options.artist);
    cfg.manualProvider = utf8(options.manualProvider);
    std::string signature = cfg.manualProvider.empty() ? "auto" : "manual:" + cfg.manualProvider;
    std::vector<std::string> skipped;
    for (const auto &id : engine::automaticTranslationOrder()) {
        const QString qid = qs(id);
        const auto *info = engine::findProvider(id);
        if (!info || !info->implemented) continue;
        if (!s.value(QStringLiteral("translation/%1/enabled").arg(qid), true).toBool()) continue;
        auto &breaker = breakers()[id];
        // A cota do MyMemory é decidida pelo saldo do dia (com aviso), não pelo disjuntor.
        if (id != "mymemory" && breaker.isOpen(nowMs())) { skipped.push_back(id); continue; }
        cfg.providers.push_back({id, true});
        signature += "|" + id;
    }
    cfg.myMemoryCharsLeft = std::size_t(myMemoryCharsLeft());
    auto runner = std::make_shared<ChainRunner>();
    const eng::ProviderInfo *source = eng::findProvider(utf8(options.sourceProviderId));
    runner->rights = source ? source->rights : eng::RightsPolicy{};
    cfg.sourceRights = &runner->rights;
    const std::string revision = eng::revisionOf(lines);
    runner->cacheKey = qs(eng::translationCacheKey(revision, engine::kDefaultTarget, signature, "", engine::kPromptVersion, runner->rights.policyVersion));
    runner->diskCache = runner->rights.cacheAllowed;
    runner->ttlMs = eng::cacheTtlMs(eng::CacheOutcome::Found, "", 0, 0, &runner->rights);
    if (runner->ttlMs <= 0) runner->ttlMs = 6LL * 3600000; // só memória, nesta sessão
    if (const auto hit = cached(runner->cacheKey, runner->diskCache)) {
        QTimer::singleShot(0, context, [onDone, t = *hit] { onDone(t); });
        return;
    }
    runner->nam = nam;
    runner->context = context;
    runner->chain = std::make_unique<eng::TranslationChain>(lines, cfg);
    runner->alive = std::move(alive);
    runner->onStatus = std::move(onStatus);
    runner->onDone = [done = std::move(onDone), skipped](const eng::Translation &t) {
        eng::Translation copy = t;
        for (const auto &id : skipped) copy.attempts.push_back(id + ":circuit_open");
        done(copy);
    };
    runner->clock.start();
    runner->step();
}

void clearTranslationCache() {
    memoryCache().clear();
    memoryOrder().clear();
    if (!cacheDir().isEmpty()) QDir(cacheDir()).removeRecursively();
}

QVariantList displayRows(const std::vector<engine::Line> &lines, const engine::Translation *translation) {
    QVariantList rows;
    const auto display = engine::alignForDisplay(lines, translation);
    rows.reserve(qsizetype(display.size()));
    for (const auto &r : display)
        rows.append(QVariantMap{{"id", qs(r.id)}, {"time", r.startMs}, {"text", qs(r.original)}, {"translation", qs(r.bilingual)},
                                {"only", qs(r.only)}, {"continuation", r.continuation}, {"gap", r.gap}, {"block", r.blockStart}});
    return rows;
}

QVariantMap translationInfo(const engine::Translation &t) {
    QVariantList attempts;
    for (const auto &a : t.attempts) attempts.append(qs(a));
    QString status;
    if (t.status == "ready") status = QStringLiteral("Tradução completa");
    else if (t.status == "partial") status = QStringLiteral("Tradução parcial");
    else if (t.status == "not_needed") status = QStringLiteral("A letra já está em português");
    else if (t.status == "unconfigured") status = QStringLiteral("Nenhum serviço de tradução ligado");
    else if (t.status == "rate_limited") status = QStringLiteral("Limite de uso do provedor atingido; tente mais tarde");
    else if (t.status == "rights_restricted") status = QStringLiteral("Tradução indisponível por restrição da fonte da letra");
    else status = QStringLiteral("Tradução indisponível");
    return {{"status", qs(t.status)}, {"statusLabel", status}, {"providerId", qs(t.providerId)}, {"providerLabel", qs(t.providerLabel)},
            {"kind", qs(std::string(engine::translationKindId(t.kind)))}, {"kindLabel", qs(std::string(engine::translationKindLabel(t.kind)))},
            {"model", qs(t.model)}, {"promptVersion", qs(t.promptVersion)}, {"completeness", t.completeness},
            {"warnings", int(t.warnings.size())}, {"detail", qs(t.detail)}, {"attempts", attempts}, {"sourceLanguage", qs(t.sourceLanguage)},
            {"unalignedText", qs(t.unalignedText)}, {"notice", qs(engine::translationNotice(t))}};
}

std::vector<engine::Line> linesFromVariant(const QVariantList &rows) {
    std::vector<engine::Line> lines;
    lines.reserve(size_t(std::min<qsizetype>(rows.size(), qsizetype(engine::kMaxLines))));
    for (qsizetype i = 0; i < rows.size() && i < qsizetype(engine::kMaxLines); ++i) {
        const QVariantMap row = rows.at(i).toMap();
        engine::Line l;
        l.id = "L" + std::to_string(i + 1);
        l.text = utf8(row.value(QStringLiteral("text")).toString());
        l.startMs = row.value(QStringLiteral("time"), -1).toInt();
        lines.push_back(std::move(l));
    }
    for (size_t i = 0; i + 1 < lines.size(); ++i) lines[i].endMs = lines[i + 1].startMs;
    return lines;
}

QVariantList referenceLinks(const LyricsTrack &track, const QString &lyricsLanguage) {
    QVariantList out;
    for (const auto &l : engine::referenceLinks(identity(track), utf8(lyricsLanguage)))
        out.append(QVariantMap{{"id", qs(l.providerId)}, {"label", qs(l.label)}, {"url", qs(l.url)}});
    return out;
}

// ------------------------------------------------------------------ Testar fontes
namespace {
struct SourceTester : std::enable_shared_from_this<SourceTester> {
    QNetworkAccessManager *nam = nullptr;
    QPointer<QObject> context;
    LyricsTrack track;
    ProviderConfig config;
    QStringList queue;
    QVariantList results;
    QElapsedTimer clock;
    std::function<void(const QVariantList &)> onDone;

    void add(const QString &id, const QString &role, const QString &status, const QString &detail) {
        const auto *info = eng::findProvider(utf8(id));
        results.append(QVariantMap{{"id", id}, {"label", info ? qs(std::string(info->label)) : id}, {"role", role},
                                   {"status", status}, {"ms", int(clock.elapsed())}, {"detail", detail}});
    }
    void next() {
        if (!context) return;
        if (queue.isEmpty()) { onDone(results); return; }
        const QString id = queue.takeFirst();
        auto self = shared_from_this();
        clock.restart();
        if (id == QLatin1String("google_web") || id == QLatin1String("mymemory")) {
            const std::vector<eng::Line> lines = {{"L1", "Good morning, my friend", 0, -1}, {"L2", "The sun is rising again", 2000, -1}};
            eng::ChainConfig cfg;
            cfg.userAgent = utf8(userAgent());
            cfg.providers.push_back({utf8(id), true});
            cfg.myMemoryCharsLeft = std::size_t(myMemoryCharsLeft());
            auto runner = std::make_shared<ChainRunner>();
            runner->nam = nam;
            runner->context = context;
            runner->chain = std::make_unique<eng::TranslationChain>(lines, cfg);
            runner->ttlMs = 0;
            runner->cacheKey = QStringLiteral("test-") + id; // nunca guardado: ttl 0 e só memória
            runner->onDone = [self, id](const eng::Translation &t) {
                const QString status = t.status == "ready" ? QStringLiteral("found")
                                     : eng::myMemoryQuotaHit(t) || t.status == "rate_limited" ? QStringLiteral("rate_limited")
                                     : QStringLiteral("error");
                self->add(id, QStringLiteral("translation"), status, status == QLatin1String("found") ? QStringLiteral("Tradução de teste recebida") : qs(t.detail));
                self->next();
            };
            runner->clock.start();
            runner->step();
            return;
        }
        if (id == QLatin1String("kugou") || id == QLatin1String("migu") || id == QLatin1String("lyricsovh")) {
            ProviderConfig only;
            only.localSidecar = only.lrclib = only.unison = only.karalyr = only.netease = only.qqmusic = only.kugou = only.migu = only.lyricsovh = false;
            if (id == QLatin1String("kugou")) only.kugou = true;
            if (id == QLatin1String("migu")) only.migu = true;
            if (id == QLatin1String("lyricsovh")) only.lyricsovh = true;
            tonal::lyrics::Query q;
            q.title = track.title; q.artist = track.artist; q.album = track.album; q.durationMs = track.durationMs;
            tonal::lyrics::fetchAlternativeLyrics(nam, q, only, [self] { return bool(self->context); }, [](const QString &) {},
                [self, id](const tonal::lyrics::LyricMatch &m, bool netError) {
                    self->add(id, QStringLiteral("lyrics"), m.found ? QStringLiteral("found") : netError ? QStringLiteral("error") : QStringLiteral("not_found"),
                              m.found ? (m.syncedLyrics.isEmpty() ? QStringLiteral("Letra sem tempos") : QStringLiteral("Letra sincronizada")) : QString());
                    self->next();
                });
            return;
        }
        eng::LookupConfig cfg;
        cfg.lrclib = id == QLatin1String("lrclib");
        cfg.unison = id == QLatin1String("unison");
        cfg.netease = id == QLatin1String("netease");
        cfg.qqmusic = id == QLatin1String("qqmusic");
        cfg.karalyr = id == QLatin1String("karalyr");
        cfg.legacy = false;
        cfg.userAgent = utf8(userAgent());
        auto runner = std::make_shared<LookupRunner>();
        runner->nam = nam;
        runner->context = context;
        runner->lookup = std::make_unique<eng::LyricsLookup>(identity(track), aliases(), cfg);
        runner->onDone = [self, id](const eng::LookupResult &r) {
            const QString status = r.found ? QStringLiteral("found") : r.status == "rate_limited" ? QStringLiteral("rate_limited")
                                 : r.status == "unavailable" ? QStringLiteral("error") : QStringLiteral("not_found");
            self->add(id, QStringLiteral("lyrics"), status, r.found ? (r.instrumental ? QStringLiteral("Instrumental") : r.synced ? QStringLiteral("Letra sincronizada") : QStringLiteral("Letra sem tempos")) : QString());
            self->next();
        };
        runner->start();
    }
};
} // namespace

void testSources(QNetworkAccessManager *nam, QObject *context, const LyricsTrack &track, const ProviderConfig &config,
                 std::function<void(const QVariantList &)> onDone) {
    auto tester = std::make_shared<SourceTester>();
    tester->nam = nam;
    tester->context = context;
    tester->track = track;
    if (tester->track.title.trimmed().isEmpty() || tester->track.artist.trimmed().isEmpty()) {
        // Sem música carregada: faixa de referência conhecida, presente nos acervos públicos.
        tester->track = LyricsTrack();
        tester->track.title = QStringLiteral("Bohemian Rhapsody");
        tester->track.artist = QStringLiteral("Queen");
        tester->track.album = QStringLiteral("A Night at the Opera");
        tester->track.durationMs = 354000;
    }
    tester->config = config;
    tester->onDone = std::move(onDone);
    const QVariantMap on = config.toVariantMap();
    for (const char *id : {"lrclib", "unison", "netease", "qqmusic", "karalyr", "kugou", "migu", "lyricsovh"}) {
        if (on.value(QLatin1String(id), true).toBool()) tester->queue << QLatin1String(id);
        else tester->add(QLatin1String(id), QStringLiteral("lyrics"), QStringLiteral("off"), QString());
    }
    QSettings s = settings();
    for (const char *id : {"mymemory", "google_web"}) {
        if (s.value(QStringLiteral("translation/%1/enabled").arg(QLatin1String(id)), true).toBool()) tester->queue << QLatin1String(id);
        else tester->add(QLatin1String(id), QStringLiteral("translation"), QStringLiteral("off"), QString());
    }
    tester->clock.start();
    tester->next();
}

} // namespace tonal::lyrics::service
