#include "playlist/PlaylistFiles.h"

#include "playlist/PlaylistExport.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>

namespace tonal::playlist {
namespace {
namespace ex = exporting;

std::string utf8(const QVariant &value) { return value.toString().toStdString(); }

ex::Playlist fromVariant(const QVariantMap &map) {
    ex::Playlist p;
    p.name = utf8(map.value("name"));
    p.description = utf8(map.value("description"));
    p.owner = utf8(map.value("owner"));
    p.source = utf8(map.value("source"));
    p.uri = utf8(map.value("uri"));
    p.visibility = utf8(map.value("visibility"));
    p.complete = map.value("complete", true).toBool();
    const auto tracks = map.value("tracks").toList();
    p.tracks.reserve(std::size_t(std::min<qsizetype>(tracks.size(), qsizetype(ex::kMaxTracksPerPlaylist) + 1)));
    for (const auto &value : tracks) {
        if (p.tracks.size() > ex::kMaxTracksPerPlaylist)
            break;
        const auto row = value.toMap();
        ex::Track t;
        t.title = utf8(row.value("title"));
        const auto artists = row.value("artists");
        if (artists.typeId() == QMetaType::QVariantList || artists.typeId() == QMetaType::QStringList) {
            for (const auto &a : artists.toList()) {
                const auto name = a.typeId() == QMetaType::QVariantMap ? a.toMap().value("name").toString() : a.toString();
                if (!name.trimmed().isEmpty())
                    t.artists.push_back(name.toStdString());
            }
        } else if (!artists.toString().trimmed().isEmpty()) {
            t.artists.push_back(utf8(artists));
        }
        t.album = utf8(row.value("album"));
        t.releaseDate = utf8(row.value("releaseDate"));
        t.addedAt = utf8(row.value("addedAt"));
        t.uri = utf8(row.value("uri"));
        t.provider = utf8(row.value("provider"));
        bool known = false;
        const auto ms = row.value("durationMs").toLongLong(&known);
        t.durationMs = known && ms >= 0 ? ms : -1;
        t.explicitContent = row.value("explicit").toBool();
        p.tracks.push_back(std::move(t));
    }
    return p;
}
} // namespace

QVariantMap writePlaylistExports(const QVariantList &playlists, const QString &folder, bool csv, bool semicolon,
                                 const QString &exportedAt) {
    QVariantList written, failed;
    int tracks = 0;
    const QDir dir(folder);
    if (folder.isEmpty() || !dir.exists()) {
        failed << QVariantMap{{"name", QString()}, {"reason", QStringLiteral("Pasta de destino inexistente.")}};
        return {{"ok", false}, {"written", written}, {"failed", failed}, {"tracks", 0}};
    }
    QSet<QString> used;
    for (const auto &value : playlists) {
        const auto map = value.toMap();
        const auto playlist = fromVariant(map);
        const auto base = QString::fromStdString(ex::fileName(playlist.name, csv ? ex::Format::Csv : ex::Format::Text));
        const auto stem = QFileInfo(base).completeBaseName(), suffix = QFileInfo(base).suffix();
        QString name = base;
        for (int n = 2; used.contains(name.toLower()) || dir.exists(name); ++n) {
            if (n > 999) {
                name.clear();
                break;
            }
            name = QStringLiteral("%1 (%2).%3").arg(stem).arg(n).arg(suffix);
        }
        if (name.isEmpty()) {
            failed << QVariantMap{{"name", map.value("name")}, {"reason", QStringLiteral("Nome de arquivo indisponível.")}};
            continue;
        }
        used.insert(name.toLower());
        const auto bytes = csv ? ex::toCsv(playlist, semicolon ? ';' : ',', true) : ex::toText(playlist, exportedAt.toStdString());
        QSaveFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size()) || !file.commit()) {
            failed << QVariantMap{{"name", map.value("name")}, {"reason", file.errorString()}};
            continue;
        }
        written << dir.filePath(name);
        tracks += int(std::min(playlist.tracks.size(), ex::kMaxTracksPerPlaylist));
    }
    return {{"ok", failed.isEmpty() && !written.isEmpty()}, {"written", written}, {"failed", failed}, {"tracks", tracks}};
}
} // namespace tonal::playlist
