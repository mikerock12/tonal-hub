#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// 0.20.0: grava a exportação TXT/CSV de playlists (formato no núcleo PlaylistExport, compartilhado com
// o Android). Um arquivo por playlist na pasta escolhida, gravação atômica (QSaveFile) e sem
// sobrescrever: nomes repetidos recebem " (2)", " (3)"...
//
// Cada playlist: { name, description, owner, source, uri, visibility, complete,
//                  tracks: [{ title, artists: [..], album, releaseDate, addedAt, uri, provider,
//                             durationMs, explicit }] }
// Devolve { ok, written: [caminhos], failed: [{ name, reason }], tracks }.
namespace tonal::playlist {
QVariantMap writePlaylistExports(const QVariantList &playlists, const QString &folder, bool csv, bool semicolon,
                                 const QString &exportedAt);
}
