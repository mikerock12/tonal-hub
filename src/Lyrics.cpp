#include "Lyrics.h"
#include "LyricsProviders.h"
#include "companion/MusicCompanion.h"
#include "lyrics/LyricsService.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include "Player.h"

Q_LOGGING_CATEGORY(lcLyrics, "tonal.lyrics", QtInfoMsg)

namespace {

constexpr int kCacheSize = 30;

} // namespace

Lyrics::Lyrics(QNetworkAccessManager *nam, Player *player, QObject *parent)
    : QObject(parent), m_nam(nam), m_player(player)
{
    connect(m_player, &Player::trackChanged, this, [this] {
        if (m_active)
            load();
    });
}

void Lyrics::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
    if (m_active)
        load();
    else if(m_status==Loading){++m_serial;m_status=Error;}
}

int Lyrics::lineAt(int positionMs) const
{
    if (m_status != Synced)
        return -1;
    const auto it = std::upper_bound(m_times.cbegin(), m_times.cend(), positionMs);
    return int(it - m_times.cbegin()) - 1;
}

int Lyrics::lineTime(int index) const
{
    return m_times.value(index, -1);
}

void Lyrics::retry()
{
    if (m_active && m_status == Error)
        load();
}
void Lyrics::reload(){
    if(!m_active||m_status==Loading)return;
    const auto uri=m_player->trackUri();m_cache.remove(uri);m_cacheOrder.removeAll(uri);m_trackUri.clear();m_retries=0;load();
}

void Lyrics::load()
{
    const QString uri = m_player->trackUri();
    if (uri == m_trackUri && m_status != Error)
        return; // já mostra (ou já busca) a letra desta faixa
    if(uri!=m_trackUri)m_retries=0;
    m_trackUri = uri;
    ++m_serial; // descarta a resposta de uma busca anterior

    Entry entry;
    if (uri.isEmpty()) {
        entry.status = Idle;
        show(entry);
        return;
    }
    const auto cached = m_cache.constFind(uri);
    if (cached != m_cache.constEnd()) {
        show(*cached);
        return;
    }
    if (!uri.startsWith(QLatin1String("spotify:track:"))) {
        show(entry); // episódio de podcast: não tem letra
        return;
    }

    entry.status = Loading;
    entry.providerLabel = QStringLiteral("LRCLIB");
    show(entry);
    const QVariantList artists = m_player->artists();
    tonal::lyrics::LyricsTrack track;
    track.artist = artists.isEmpty() ? QString() : artists.first().toMap().value(QStringLiteral("name")).toString();
    for (const QVariant &a : artists)
        track.artists << a.toMap().value(QStringLiteral("name")).toString();
    track.title = m_player->trackName();
    track.album = m_player->albumName();
    track.durationMs = m_player->durationMs();
    const auto cfg = tonal::lyrics::ProviderConfig::load();
    const int serial = m_serial;
    tonal::lyrics::service::lookup(
        m_nam, this, track, cfg, [this, serial] { return serial == m_serial; },
        [this, serial](const QString &status) {
            if (serial != m_serial)
                return;
            m_providerLabel = status;
            emit changed();
        },
        [this, serial](const tonal::lyrics::engine::LookupResult &r) {
            if (serial != m_serial)
                return;
            if (r.found) {
                const QString text = QString::fromStdString(r.text);
                Entry found = entryFromMatch(QString::fromStdString(r.providerLabel), r.instrumental, r.synced ? text : QString(),
                                             r.synced ? QString() : text);
                found.providerId = QString::fromStdString(r.providerId);
                cacheAndShow(found);
                return;
            }
            const bool temporary = r.status == "unavailable" || r.status == "rate_limited";
            if (temporary && m_retries < 2) {
                const int delay = std::max(r.retryAfterMs, 1500 * (1 << m_retries++));
                QTimer::singleShot(std::min(delay, 60000), this, [this, serial] {
                    if (serial == m_serial && m_active) {
                        m_status = Error;
                        load();
                    }
                });
                return;
            }
            Entry missing;
            missing.status = temporary ? Error : NotFound;
            missing.providerLabel = QStringLiteral("LRCLIB + alternativas");
            if (missing.status == NotFound)
                cacheAndShow(missing);
            else
                show(missing);
        });
}

void Lyrics::cacheAndShow(const Entry &entry)
{
    if (!m_cache.contains(m_trackUri)) {
        m_cacheOrder << m_trackUri;
        if (m_cacheOrder.size() > kCacheSize)
            m_cache.remove(m_cacheOrder.takeFirst());
    }
    m_cache.insert(m_trackUri, entry);
    show(entry);
}

Lyrics::Entry Lyrics::entryFromMatch(const QString &providerLabel, bool instrumental,
                                     const QString &syncedText, const QString &plainText) const
{
    Entry entry;
    entry.providerLabel = providerLabel;
    if (instrumental) {
        entry.status = Instrumental;
        return entry;
    }
    // Mesmo leitor LRC do núcleo compartilhado (offset, marcas por palavra, várias marcas por linha).
    const QVariantList rows = MusicCompanion::parseLyrics(syncedText.trimmed().isEmpty() ? plainText : syncedText);
    const bool synced = !syncedText.trimmed().isEmpty() && !rows.isEmpty() && rows.first().toMap().value(QStringLiteral("time")).toInt() >= 0;
    if (rows.isEmpty())
        return entry;
    entry.status = synced ? Synced : Plain;
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        entry.times << (synced ? row.value(QStringLiteral("time")).toInt() : -1);
        entry.texts << row.value(QStringLiteral("text")).toString();
    }
    return entry;
}

void Lyrics::show(const Entry &entry)
{
    m_status = entry.status;
    m_providerLabel = entry.providerLabel;
    m_providerId = entry.providerId;
    m_times = entry.times;
    m_lines.clear();
    m_lines.reserve(entry.texts.size());
    for (qsizetype i = 0; i < entry.texts.size(); ++i) {
        m_lines.append(QVariantMap { { QStringLiteral("time"), entry.times.value(i, -1) },
                                     { QStringLiteral("text"), entry.texts.at(i) } });
    }
    emit changed();
}
