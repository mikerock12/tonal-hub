#include "playback/PlaybackMemoryStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>

namespace {

QString qstr(const std::string &s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); }
std::string stdstr(const QString &s) {
    const QByteArray bytes = s.toUtf8();
    return std::string(bytes.constData(), std::size_t(bytes.size()));
}

}  // namespace

PlaybackMemoryStore::PlaybackMemoryStore(const QString &filePath, QObject *parent)
    : QObject(parent), m_filePath(filePath) {}

bool PlaybackMemoryStore::saveSnapshot(const tonal::playback::PlaybackSnapshot &snapshot) const {
    if (m_filePath.isEmpty()) return false;
    const std::string payload = tonal::playback::serializePlaybackMemory(snapshot);
    if (payload.empty()) return false;
    const QFileInfo info(m_filePath);
    if (!QDir().mkpath(info.absolutePath())) return false;
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    const qint64 written = file.write(payload.data(), qint64(payload.size()));
    if (written != qint64(payload.size())) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

std::optional<tonal::playback::PlaybackSnapshot> PlaybackMemoryStore::loadSnapshot() const {
    if (m_filePath.isEmpty()) return std::nullopt;
    QFile file(m_filePath);
    if (!file.exists()) return std::nullopt;
    const qint64 size = file.size();
    if (size <= 0 || static_cast<std::size_t>(size) > tonal::playback::kPlaybackMemoryMaxBytes)
        return std::nullopt;
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    const QByteArray raw = file.readAll();
    if (raw.isEmpty() || static_cast<std::size_t>(raw.size()) > tonal::playback::kPlaybackMemoryMaxBytes)
        return std::nullopt;
    return tonal::playback::parsePlaybackMemory(
        std::string_view(raw.constData(), std::size_t(raw.size())));
}

void PlaybackMemoryStore::clearState() const {
    if (m_filePath.isEmpty()) return;
    QFile::remove(m_filePath);
}

tonal::playback::MemoryTrack PlaybackMemoryStore::trackFromVariant(const QVariantMap &map,
                                                                   std::string_view mode) {
    tonal::playback::MemoryTrack t;
    t.provider = stdstr(map.value(QStringLiteral("provider")).toString());
    t.uri = stdstr(map.value(QStringLiteral("uri")).toString());
    t.id = stdstr(map.value(QStringLiteral("id")).toString());
    t.title = stdstr(map.value(QStringLiteral("title"), map.value(QStringLiteral("name"))).toString());
    t.artist = stdstr(map.value(QStringLiteral("artist"), map.value(QStringLiteral("artists"))).toString());
    const QVariantList credits = map.value(QStringLiteral("artistCredits")).toList();
    for (const QVariant &entry : credits) {
        const QVariantMap cm = entry.toMap();
        tonal::playback::ArtistCredit credit;
        credit.name = stdstr(cm.value(QStringLiteral("name")).toString());
        credit.id = stdstr(cm.value(QStringLiteral("id")).toString());
        credit.uri = stdstr(cm.value(QStringLiteral("uri")).toString());
        if (!credit.name.empty() || !credit.id.empty()) t.artistCredits.push_back(std::move(credit));
    }
    if (t.artistCredits.empty()) {
        const QString artistId = map.value(QStringLiteral("artistId")).toString();
        if (!artistId.isEmpty() || !t.artist.empty()) {
            tonal::playback::ArtistCredit credit;
            credit.name = t.artist;
            credit.id = stdstr(artistId);
            if (!artistId.isEmpty()) credit.uri = "spotify:artist:" + credit.id;
            t.artistCredits.push_back(std::move(credit));
        }
    }
    t.album = stdstr(map.value(QStringLiteral("album")).toString());
    t.albumId = stdstr(map.value(QStringLiteral("albumId")).toString());
    t.albumUri = stdstr(map.value(QStringLiteral("albumUri")).toString());
    if (t.albumUri.empty() && !t.albumId.empty() && mode == "spotify") {
        t.albumUri = "spotify:album:" + t.albumId;
    }
    t.coverUrl = stdstr(map.value(QStringLiteral("coverUrl"), map.value(QStringLiteral("image"))).toString());
    t.coverUrlLarge = stdstr(map.value(QStringLiteral("coverUrlLarge"), map.value(QStringLiteral("image"), map.value(QStringLiteral("coverUrl")))).toString());
    t.genre = stdstr(map.value(QStringLiteral("genre")).toString());
    t.localFile = stdstr(map.value(QStringLiteral("localFile")).toString());
    t.stream = stdstr(map.value(QStringLiteral("stream")).toString());
    t.server = stdstr(map.value(QStringLiteral("server")).toString());
    t.account = stdstr(map.value(QStringLiteral("account")).toString());
    t.durationMs = map.value(QStringLiteral("durationMs"), map.value(QStringLiteral("duration_ms"))).toInt();
    t.year = map.value(QStringLiteral("year")).toInt();
    t.playable = map.contains(QStringLiteral("playable")) ? map.value(QStringLiteral("playable")).toBool() : true;
    t.mixExternal = map.value(QStringLiteral("mixExternal")).toBool();
    t.queueAdded = map.value(QStringLiteral("queueAdded")).toLongLong();
    t.contextIndex = map.value(QStringLiteral("contextIndex"), -1).toInt();
    return t;
}

QVariantMap PlaybackMemoryStore::trackToVariant(const tonal::playback::MemoryTrack &t,
                                                bool spotifyQueueRow) {
    QVariantList credits;
    for (const auto &c : t.artistCredits) {
        QVariantMap cm;
        cm.insert(QStringLiteral("name"), qstr(c.name));
        if (!c.id.empty()) cm.insert(QStringLiteral("id"), qstr(c.id));
        if (!c.uri.empty()) cm.insert(QStringLiteral("uri"), qstr(c.uri));
        credits << cm;
    }
    const QString firstArtistId = t.artistCredits.empty() ? QString() : qstr(t.artistCredits.front().id);
    if (spotifyQueueRow) {
        QVariantMap m;
        m.insert(QStringLiteral("uri"), qstr(t.uri));
        m.insert(QStringLiteral("name"), qstr(t.title));
        m.insert(QStringLiteral("artists"), qstr(t.artist));
        m.insert(QStringLiteral("artistId"), firstArtistId);
        m.insert(QStringLiteral("artistCredits"), credits);
        m.insert(QStringLiteral("album"), qstr(t.album));
        m.insert(QStringLiteral("albumId"), qstr(t.albumId));
        m.insert(QStringLiteral("year"), t.year);
        m.insert(QStringLiteral("coverUrl"), qstr(t.coverUrl));
        m.insert(QStringLiteral("durationMs"), t.durationMs);
        m.insert(QStringLiteral("mixExternal"), t.mixExternal);
        m.insert(QStringLiteral("queueAdded"), qint64(t.queueAdded));
        if (t.contextIndex >= 0) m.insert(QStringLiteral("contextIndex"), t.contextIndex);
        return m;
    }
    QVariantMap m;
    m.insert(QStringLiteral("provider"), qstr(t.provider));
    m.insert(QStringLiteral("id"), qstr(t.id));
    if (!t.uri.empty()) m.insert(QStringLiteral("uri"), qstr(t.uri));
    m.insert(QStringLiteral("title"), qstr(t.title));
    m.insert(QStringLiteral("artist"), qstr(t.artist));
    if (!firstArtistId.isEmpty()) m.insert(QStringLiteral("artistId"), firstArtistId);
    if (!credits.isEmpty()) m.insert(QStringLiteral("artistCredits"), credits);
    m.insert(QStringLiteral("album"), qstr(t.album));
    if (!t.albumId.empty()) m.insert(QStringLiteral("albumId"), qstr(t.albumId));
    if (!t.albumUri.empty()) m.insert(QStringLiteral("albumUri"), qstr(t.albumUri));
    m.insert(QStringLiteral("image"), qstr(t.coverUrlLarge.empty() ? t.coverUrl : t.coverUrlLarge));
    m.insert(QStringLiteral("coverUrl"), qstr(t.coverUrl));
    if (!t.genre.empty()) m.insert(QStringLiteral("genre"), qstr(t.genre));
    if (!t.localFile.empty()) m.insert(QStringLiteral("localFile"), qstr(t.localFile));
    if (!t.stream.empty()) m.insert(QStringLiteral("stream"), qstr(t.stream));
    if (!t.server.empty()) m.insert(QStringLiteral("server"), qstr(t.server));
    if (!t.account.empty()) m.insert(QStringLiteral("account"), qstr(t.account));
    m.insert(QStringLiteral("durationMs"), t.durationMs);
    if (t.year > 0) m.insert(QStringLiteral("year"), t.year);
    m.insert(QStringLiteral("playable"), t.playable);
    m.insert(QStringLiteral("kind"), QStringLiteral("track"));
    return m;
}

QVariantMap PlaybackMemoryStore::trackToOrderedRow(const tonal::playback::MemoryTrack &t) {
    QVariantMap row = trackToVariant(t, false);
    row.insert(QStringLiteral("name"), qstr(t.title));
    row.insert(QStringLiteral("artists"), qstr(t.artist));
    row.insert(QStringLiteral("mixExternal"), t.mixExternal);
    row.insert(QStringLiteral("queueAdded"), qint64(t.queueAdded));
    if (t.contextIndex >= 0) row.insert(QStringLiteral("contextIndex"), t.contextIndex);
    return row;
}

bool PlaybackMemoryStore::saveIndieState(const QVariantMap &current,
                                         const QVariantList &queue,
                                         int queueIndex,
                                         int positionMs,
                                         const QString &contextTitle,
                                         const QString &contextType) const {
    if (current.isEmpty()) return false;
    tonal::playback::PlaybackSnapshot snap;
    snap.app = "indie";
    snap.mode = current.value(QStringLiteral("provider")).toString() == QLatin1String("Local") &&
                        queue.size() <= 1
                    ? "local"
                    : "indie";
    snap.savedAtMs = QDateTime::currentMSecsSinceEpoch();
    snap.contextTitle = stdstr(contextTitle);
    snap.contextType = stdstr(contextType);
    snap.positionMs = positionMs;
    snap.queueIndex = queueIndex;
    snap.queueOrdered = true;
    snap.current = trackFromVariant(current, snap.mode);
    for (const QVariant &entry : queue) {
        snap.queue.push_back(trackFromVariant(entry.toMap(), snap.mode));
    }
    return saveSnapshot(snap);
}

QVariantMap PlaybackMemoryStore::loadIndieState() const {
    const auto loaded = loadSnapshot();
    if (!loaded || !loaded->valid() || loaded->app != "indie") {
        return {{QStringLiteral("valid"), false}};
    }
    const auto &snap = *loaded;
    // Se a faixa atual é arquivo local, exige que o arquivo ainda exista.
    if (!snap.current.localFile.empty()) {
        const QUrl url(qstr(snap.current.localFile));
        const QString localPath = url.isLocalFile() ? url.toLocalFile() : qstr(snap.current.localFile);
        if (!QFileInfo::exists(localPath)) {
            return {{QStringLiteral("valid"), false}};
        }
    }
    QVariantList queue;
    queue.reserve(qsizetype(snap.queue.size()));
    for (const auto &item : snap.queue) {
        queue << trackToVariant(item, false);
    }
    return {
        {QStringLiteral("valid"), true},
        {QStringLiteral("mode"), qstr(snap.mode)},
        {QStringLiteral("contextTitle"), qstr(snap.contextTitle)},
        {QStringLiteral("contextType"), qstr(snap.contextType)},
        {QStringLiteral("positionMs"), snap.positionMs},
        {QStringLiteral("queueIndex"), snap.queueIndex},
        {QStringLiteral("current"), trackToVariant(snap.current, false)},
        {QStringLiteral("queue"), queue},
    };
}
