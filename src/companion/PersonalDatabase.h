#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <functional>
class QIODevice;
namespace personal {
QJsonObject load(const QString &path);
QJsonArray playlistSummaries(const QJsonArray &playlists);
QJsonObject playlistById(const QString &path,const QString &id);
QJsonArray playlistKeys(const QString &path,const QString &id,int start,int limit);
QJsonObject tracksById(const QString &path, const QStringList &ids);
QJsonArray trackPage(const QString &path, const QString &after, const QString &search, int limit);
qint64 trackCount(const QString &path);
bool storyTracks(const QString &path,qint64 cutoff,QJsonArray &tracks);
QString writeError();
using BackupProgress = std::function<bool(qint64)>;
bool writeBackup(const QString &path, QIODevice &output, const QString &module, QString &error, const BackupProgress &progress={});
bool readBackup(const QString &path, QIODevice &input, const QString &module, QString &error, const BackupProgress &progress={});
QJsonObject historySnapshot(const QString &path,const QJsonObject &current,qint64 cutoff);
QJsonObject fullSnapshot(const QString &path);
bool save(const QString &path,const QJsonObject &data,QJsonObject &previous);
}
