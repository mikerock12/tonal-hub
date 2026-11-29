#include "PersonalDatabase.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QIODevice>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <functional>

namespace {
thread_local QString lastWriteError;

bool database(const QString &path, const std::function<bool(QSqlDatabase &)> &fn, bool readOnly = false) {
  const auto name = QUuid::createUuid().toString();
  bool ok = false;
  {
    auto db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(path);
    db.setConnectOptions(readOnly ? "QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=500"
                                  : "QSQLITE_BUSY_TIMEOUT=5000");
    if (db.open()) {
      if (readOnly) {
        ok = fn(db);
      } else {
        QSqlQuery q(db);
        if (q.exec("PRAGMA user_version") && q.next()) {
          const auto version = q.value(0).toInt();
          q.finish();
          if (version == 3) {
            ok = fn(db);
          } else if (version < 3 && q.exec("PRAGMA journal_mode=WAL") &&
                     q.exec("PRAGMA synchronous=FULL") && db.transaction()) {
            const bool schema =
                q.exec("CREATE TABLE IF NOT EXISTS settings(id TEXT PRIMARY KEY,json TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS tracks(id TEXT PRIMARY KEY,provider TEXT,title TEXT,artist TEXT,genre TEXT,json TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS listens(id TEXT PRIMARY KEY,track_id TEXT,started_at INTEGER,listened_ms INTEGER,qualified INTEGER,json TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS favorites(id TEXT PRIMARY KEY,position INTEGER,json TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS playlists(id TEXT PRIMARY KEY,name TEXT,position INTEGER,json TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS playlist_items(playlist_id TEXT,position INTEGER,track_id TEXT,PRIMARY KEY(playlist_id,position))") &&
                q.exec("CREATE INDEX IF NOT EXISTS listens_date ON listens(started_at)") &&
                q.exec("CREATE INDEX IF NOT EXISTS tracks_artist ON tracks(artist)") &&
                q.exec("CREATE INDEX IF NOT EXISTS playlist_items_track ON playlist_items(track_id)") &&
                q.exec("CREATE INDEX IF NOT EXISTS favorites_position ON favorites(position,id)") &&
                q.exec("CREATE TABLE IF NOT EXISTS artwork(id TEXT PRIMARY KEY,image TEXT NOT NULL)") &&
                q.exec("CREATE TABLE IF NOT EXISTS playlist_artwork(playlist_id TEXT PRIMARY KEY,cover_id TEXT NOT NULL)") &&
                q.exec("CREATE INDEX IF NOT EXISTS playlist_artwork_cover ON playlist_artwork(cover_id)") &&
                q.exec("CREATE INDEX IF NOT EXISTS tracks_search_fields ON tracks(id,title,artist)") &&
                q.exec("PRAGMA user_version=3");
            if (schema && db.commit()) ok = fn(db);
            else db.rollback();
          }
        }
        if (!ok && q.lastError().nativeErrorCode().toInt() == 13)
          lastWriteError = QStringLiteral("Armazenamento insuficiente");
      }
      db.close();
    }
  }
  QSqlDatabase::removeDatabase(name);
  return ok;
}
QByteArray json(const QJsonObject &o){return QJsonDocument(o).toJson(QJsonDocument::Compact);}
const QString playlistWithArtwork=
    QStringLiteral("SELECT p.id,p.json,a.image FROM playlists p LEFT JOIN playlist_artwork l ON l.playlist_id=p.id "
                   "LEFT JOIN artwork a ON a.id=l.cover_id");

bool writePlaylistArtwork(QSqlDatabase &db,const QString &id,QJsonObject &row) {
  const auto cover=row.take("cover").toString();
  QSqlQuery q(db);
  q.prepare("DELETE FROM playlist_artwork WHERE playlist_id=?");
  q.addBindValue(id);
  if(!q.exec())return false;
  if(cover.isEmpty())return true;
  const auto hash=QString::fromLatin1(QCryptographicHash::hash(cover.toUtf8(),QCryptographicHash::Sha256).toHex());
  q.prepare("INSERT OR IGNORE INTO artwork VALUES(?,?)");
  q.addBindValue(hash);
  q.addBindValue(cover);
  if(!q.exec())return false;
  q.prepare("INSERT INTO playlist_artwork VALUES(?,?)");
  q.addBindValue(id);
  q.addBindValue(hash);
  return q.exec();
}

QMap<QString,QJsonObject> rows(const QJsonObject &data,const QString &table){
  QMap<QString,QJsonObject> out;
  if(table=="tracks"){auto all=data["tracks"].toObject();for(auto it=all.begin();it!=all.end();++it)out[it.key()]=it.value().toObject();return out;}
  if(table=="settings"){auto value=data;for(auto k:{"tracks","events","favorites","playlists"})value.remove(k);out["preferences"]=value;return out;}
  auto array=data[table=="listens"?"events":table].toArray();int n=0;
  for(auto v:array){QJsonObject o=table=="favorites"?QJsonObject{{"key",v},{"position",n}}:v.toObject();if(table=="playlists")o["position"]=n;
    QString id=table=="favorites"?v.toString():table=="playlists"?o["id"].toString():o["session"].toString();if(id.isEmpty())id=QString::number(n)+"|"+o["key"].toString();out[id]=o;n++;}return out;
}
}
namespace personal {
QJsonArray playlistSummaries(const QJsonArray &playlists){
  QJsonArray result;
  for(const auto value:playlists){
    const auto row=value.toObject();
    result.append(QJsonObject{{"id",row.value("id")},{"name",row.value("name")}});
  }
  return result;
}
QJsonObject load(const QString &path){
  QJsonObject result;
  if(!QFileInfo::exists(path))return result;
  if(!database(path,[&](auto &db){
    QSqlQuery q(db);
    if(!q.exec("SELECT json FROM settings WHERE id='preferences'"))return false;
    if(q.next())result=QJsonDocument::fromJson(q.value(0).toByteArray()).object();
    QJsonArray events,favorites,playlists;
    if(!q.exec("SELECT json FROM (SELECT id,started_at,json FROM listens ORDER BY started_at DESC,id DESC LIMIT 10000) ORDER BY started_at,id"))return false;
    while(q.next())events.append(QJsonDocument::fromJson(q.value(0).toByteArray()).object());
    if(!q.exec("SELECT id FROM favorites ORDER BY position,id"))return false;
    while(q.next())favorites.append(q.value(0).toString());
    if(!q.exec("SELECT id,name FROM playlists ORDER BY position,id"))return false;
    while(q.next())playlists.append(QJsonObject{{"id",q.value(0).toString()},{"name",q.value(1).toString()}});
    result["events"]=events;
    result["favorites"]=favorites;
    result["playlists"]=playlists;
    return true;
  },true))return {};
  return result;
}
QJsonObject playlistById(const QString &path,const QString &id){
  QJsonObject result;
  if(!QFileInfo::exists(path))return result;
  database(path,[&](auto &db){
    QSqlQuery q(db);
    q.prepare(playlistWithArtwork+" WHERE p.id=?");
    q.addBindValue(id);
    bool joined=q.exec();
    if(!joined){ // Schema 1 is readable before the first writable open.
      q.prepare("SELECT id,json FROM playlists WHERE id=?");
      q.addBindValue(id);
      if(!q.exec())return false;
    }
    if(!q.next())return false;
    result=QJsonDocument::fromJson(q.value(1).toByteArray()).object();
    if(joined&&!q.isNull(2))result["cover"]=q.value(2).toString();
    result.remove("position");
    q.finish();
    QJsonArray entries;
    q.prepare("SELECT track_id FROM playlist_items WHERE playlist_id=? ORDER BY position");
    q.addBindValue(id);
    if(!q.exec())return false;
    while(q.next())entries.append(q.value(0).toString());
    // A legacy or damaged index must not silently erase an existing playlist.
    if(entries==result.value("tracks").toArray())result["tracks"]=entries;
    return true;
  },true);
  return result;
}
QJsonArray playlistKeys(const QString &path,const QString &id,int start,int limit){
  QJsonArray result;
  if(!QFileInfo::exists(path))return result;
  database(path,[&](auto &db){
    QSqlQuery q(db);
    q.prepare("SELECT track_id FROM playlist_items WHERE playlist_id=? AND position>=? ORDER BY position LIMIT ?");
    q.addBindValue(id);
    q.addBindValue(start);
    q.addBindValue(limit);
    if(!q.exec())return false;
    while(q.next())result.append(q.value(0).toString());
    return true;
  },true);
  return result;
}
QJsonObject tracksById(const QString &path, const QStringList &ids) {
  QJsonObject result;
  if (ids.isEmpty() || !QFileInfo::exists(path)) return result;
  database(path, [&](auto &db) {
    QSqlQuery q(db);
    for (qsizetype start = 0; start < ids.size(); start += 200) {
      const auto batch = ids.mid(start, 200);
      q.prepare("SELECT id,json FROM tracks WHERE id IN (" + QStringList(batch.size(), "?").join(',') + ")");
      for (const auto &id : batch) q.addBindValue(id);
      if (!q.exec()) return false;
      while (q.next()) result[q.value(0).toString()] = QJsonDocument::fromJson(q.value(1).toByteArray()).object();
    }
    return true;
  }, true);
  return result;
}
QJsonArray trackPage(const QString &path, const QString &after, const QString &search, int limit) {
  QJsonArray result;
  if (!QFileInfo::exists(path)) return result;
  database(path, [&](auto &db) {
    QSqlQuery q(db);
    if(search.isEmpty()){
      q.prepare("SELECT id,json FROM tracks WHERE id>? ORDER BY id LIMIT ?");
    }else{
      const QString indexed="SELECT t.id,t.json FROM (SELECT id FROM tracks INDEXED BY tracks_search_fields "
          "WHERE id>? AND (instr(lower(title),lower(?))>0 OR instr(lower(artist),lower(?))>0) "
          "ORDER BY id LIMIT ?) matches JOIN tracks t ON t.id=matches.id ORDER BY matches.id";
      if(!q.prepare(indexed)){
        // A pre-V4 connection may be open before the worker creates the covering index.
        if(!q.prepare("SELECT id,json FROM tracks WHERE id>? AND "
                      "(instr(lower(title),lower(?))>0 OR instr(lower(artist),lower(?))>0) ORDER BY id LIMIT ?"))
          return false;
      }
    }
    q.addBindValue(after.isEmpty()?QStringLiteral(""):after);
    if(!search.isEmpty()){q.addBindValue(search);q.addBindValue(search);}
    q.addBindValue(std::clamp(limit,1,201));
    if(!q.exec())return false;
    while(q.next())result.append(QJsonObject{{"key",q.value(0).toString()},
      {"track",QJsonDocument::fromJson(q.value(1).toByteArray()).object()}});
    return true;
  },true);
  return result;
}
qint64 trackCount(const QString &path) {
  qint64 total = 0;
  if (QFileInfo::exists(path)) database(path, [&](auto &db) {
    QSqlQuery q(db);
    if (!q.exec("SELECT COUNT(*) FROM tracks") || !q.next()) return false;
    total = q.value(0).toLongLong();
    return true;
  }, true);
  return total;
}
bool storyTracks(const QString &path,qint64 cutoff,QJsonArray &tracks) {
  return database(path,[&](auto &db){
    QSqlQuery q(db);
    q.prepare("SELECT t.json FROM (SELECT l.track_id,SUM(l.listened_ms) AS duration FROM listens l "
              "JOIN tracks m ON m.id=l.track_id WHERE l.started_at>=? AND l.started_at<=? "
              "AND l.listened_ms>0 AND m.title<>'' GROUP BY l.track_id ORDER BY duration DESC,l.track_id LIMIT 8) ranked "
              "JOIN tracks t ON t.id=ranked.track_id ORDER BY ranked.duration DESC,ranked.track_id");
    q.addBindValue(cutoff);
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if(!q.exec())return false;
    while(q.next())tracks.append(QJsonDocument::fromJson(q.value(0).toByteArray()).object());
    return !q.lastError().isValid();
  },true);
}
QString writeError() { return lastWriteError; }
bool save(const QString &path,const QJsonObject &data,QJsonObject &previous){
  lastWriteError.clear();
  bool ok=database(path,[&](auto &db){if(!db.transaction())return false;bool success=true;QJsonObject oldData=previous;
    const auto exec = [&](QSqlQuery &q) {
      if (q.exec()) return true;
      if (q.lastError().nativeErrorCode().toInt() == 13)
        lastWriteError = QStringLiteral("Armazenamento insuficiente");
      return false;
    };
    if(data.value("libraryEpoch")!=previous.value("libraryEpoch")){for(auto table:{"settings","tracks","listens","favorites","playlists","playlist_items","playlist_artwork","artwork"}){QSqlQuery q(db);success=q.exec("DELETE FROM "+QString(table))&&success;}oldData={};}
    else if(data.value("historyEpoch")!=previous.value("historyEpoch")){QSqlQuery q(db);success=q.exec("DELETE FROM listens")&&success;oldData["events"]=QJsonArray();}
    for(const auto &table:QStringList{"settings","tracks","listens","favorites","playlists"}){
      auto next=rows(data,table),old=rows(oldData,table);
      for(auto it=old.begin();it!=old.end();++it)if(table!="listens"&&table!="tracks"&&!next.contains(it.key())){
        QSqlQuery q(db);
        if(table=="playlists"){
          q.prepare("DELETE FROM playlist_artwork WHERE playlist_id=?");
          q.addBindValue(it.key());
          success=exec(q)&&success;
        }
        q.prepare("DELETE FROM "+table+" WHERE id=?");q.addBindValue(it.key());success=exec(q)&&success;
      }
      for(auto it=next.begin();it!=next.end();++it){
        if(old.value(it.key())==it.value())continue;
        auto row=it.value();
        if(table=="playlists"&&!row.contains("tracks")){
          QSqlQuery q(db);
          q.prepare("SELECT json FROM playlists WHERE id=?");
          q.addBindValue(it.key());
          if(!exec(q)||!q.next()){success=false;continue;}
          auto saved=QJsonDocument::fromJson(q.value(0).toByteArray()).object();
          saved["position"]=row.value("position");
          row=saved;
        }else if(table=="playlists"){
          success=writePlaylistArtwork(db,it.key(),row)&&success;
        }
        QStringList columns{"id","json"};
        QVariantList values{it.key(),json(row)};
        auto add=[&](QString k,QVariant v){columns<<k;values<<v;};
        if(table=="tracks"){for(auto k:{"provider","title","artist","genre"})add(k,row[k].toString());}
        if(table=="listens"){add("track_id",row["key"].toString());add("started_at",qint64(row["at"].toDouble()));add("listened_ms",qint64(row["ms"].toDouble()));add("qualified",row["play"].toBool());}
        if(table=="favorites"||table=="playlists")add("position",row["position"].toInt());if(table=="playlists")add("name",row["name"].toString());
        QStringList placeholders(columns.size(), "?");
        QString statement = "INSERT OR REPLACE INTO "+table+" ("+columns.join(',')+") VALUES ("+placeholders.join(',')+")";
        if (table == "tracks") {
          statement = "INSERT INTO tracks ("+columns.join(',')+") VALUES ("+placeholders.join(',')+
              ") ON CONFLICT(id) DO UPDATE SET json=excluded.json,provider=excluded.provider,title=excluded.title,artist=excluded.artist,genre=excluded.genre";
        }
        QSqlQuery q(db);
        q.prepare(statement);
        for (const auto &value : values) q.addBindValue(value);
        success = exec(q) && success;
      }
    }
    if (data["playlists"] != oldData["playlists"]) {
      const auto old = rows(oldData, "playlists");
      const auto next = rows(data, "playlists");
      QSet<QString> changed;
      for (auto it = old.cbegin(); it != old.cend(); ++it)
        if (!next.contains(it.key())) changed.insert(it.key());
      for (auto it = next.cbegin(); it != next.cend(); ++it)
        if (it.value().contains("tracks") && (!old.contains(it.key()) || old.value(it.key()).value("tracks") != it.value().value("tracks")))
          changed.insert(it.key());
      QSqlQuery prune(db);
      success=prune.exec("DELETE FROM artwork WHERE NOT EXISTS(SELECT 1 FROM playlist_artwork WHERE cover_id=artwork.id)")&&success;
      QSqlQuery clear(db), insert(db);
      success = clear.prepare("DELETE FROM playlist_items WHERE playlist_id=?") && success;
      success = insert.prepare("INSERT INTO playlist_items VALUES (?,?,?)") && success;
      for (const auto &id : changed) {
        clear.bindValue(0, id);
        success = exec(clear) && success;
        int position = 0;
        for (auto track : next.value(id).value("tracks").toArray()) {
          insert.bindValue(0, id);
          insert.bindValue(1, position++);
          insert.bindValue(2, track.toString());
          success = exec(insert) && success;
        }
      }
    }
    if(success&&db.commit())return true;
    if(db.lastError().nativeErrorCode().toInt()==13)lastWriteError=QStringLiteral("Armazenamento insuficiente");
    db.rollback();
    return false;});if(ok){previous=data;previous.remove("tracks");previous["playlists"]=playlistSummaries(data.value("playlists").toArray());}return ok;
}
}

namespace personal {
QJsonObject historySnapshot(const QString &path,const QJsonObject &current,qint64 cutoff){
 QJsonObject result=current;QJsonObject tracks=current["tracks"].toObject();QJsonArray events=current["events"].toArray();
 const bool ok=database(path,[&](auto &db){
  QSqlQuery q(db);if(!q.exec("CREATE TEMP TABLE active_sessions(id TEXT PRIMARY KEY)"))return false;
  q.prepare("INSERT OR IGNORE INTO active_sessions VALUES(?)");int index=0;
  for(auto v:events){auto e=v.toObject();QString id=e["session"].toString();if(id.isEmpty())id=QString::number(index)+"|"+e["key"].toString();q.bindValue(0,id);if(!q.exec())return false;++index;}
  q.exec("SELECT id,json FROM tracks WHERE id IN (SELECT track_id FROM listens WHERE id IN (SELECT id FROM active_sessions))");
  while(q.next()){QString id=q.value(0).toString();if(!tracks.contains(id))tracks[id]=QJsonDocument::fromJson(q.value(1).toByteArray()).object();}
  q.prepare("SELECT l.track_id,MIN(l.started_at),SUM(l.listened_ms),SUM(l.qualified),t.json,MAX(l.started_at) FROM listens l JOIN tracks t ON t.id=l.track_id WHERE l.started_at>=? AND l.started_at<=? AND NOT EXISTS(SELECT 1 FROM active_sessions a WHERE a.id=l.id) GROUP BY l.track_id,date(l.started_at/1000,'unixepoch','localtime')");
  q.addBindValue(cutoff);q.addBindValue(QDateTime::currentMSecsSinceEpoch());if(!q.exec())return false;
  while(q.next()){QString key=q.value(0).toString();if(!tracks.contains(key))tracks[key]=QJsonDocument::fromJson(q.value(4).toByteArray()).object();events.append(QJsonObject{{"key",key},{"at",q.value(1).toDouble()},{"ms",q.value(2).toDouble()},{"plays",q.value(3).toInt()},{"lastAt",q.value(5).toDouble()}});}
  return true;
 });if(!ok)result["historyError"]=true;result["tracks"]=tracks;result["events"]=events;return result;
}
QJsonObject fullSnapshot(const QString &path){
 QJsonObject result;
 database(path,[&](auto &db){QSqlQuery q(db);q.exec("SELECT json FROM settings WHERE id='preferences'");if(q.next())result=QJsonDocument::fromJson(q.value(0).toByteArray()).object();QJsonObject tracks;q.exec("SELECT id,json FROM tracks");while(q.next())tracks[q.value(0).toString()]=QJsonDocument::fromJson(q.value(1).toByteArray()).object();result["tracks"]=tracks;
 for(auto table:{"listens","favorites","playlists"}){QJsonArray list;QString order=QString(table)=="listens"?"started_at,id":"position";q.exec("SELECT json FROM "+QString(table)+" ORDER BY "+order);while(q.next()){auto row=QJsonDocument::fromJson(q.value(0).toByteArray()).object();if(QString(table)=="favorites")list.append(row["key"]);else{row.remove("position");list.append(row);}}result[QString(table)=="listens"?"events":table]=list;}return true;});return result;
}
}

namespace {
const QStringList backupTables{"settings","tracks","listens","favorites","playlists"};
constexpr qint64 maximumBackupRow=8*1024*1024;
const QString backupFormat=QStringLiteral("tonal-personal-backup");

QJsonObject readObject(const QByteArray &line) {
  QJsonParseError error;
  const auto doc=QJsonDocument::fromJson(line,&error);
  return error.error==QJsonParseError::NoError ? doc.object() : QJsonObject{};
}

bool insertBackupRow(QSqlDatabase &db, const QString &table, const QString &id,
                     QJsonObject row, QString &error, const QString &epoch) {
  QSqlQuery q(db);
  QStringList columns{"id","json"};
  QVariantList values{id};
  if(table=="settings"){
    if(id!="preferences"||row.contains("tracks")||row.contains("listens")||
       row.contains("events")||row.contains("playlists")||row.contains("favorites"))return false;
    row["libraryEpoch"]=epoch;
  }else if(table=="tracks"){
    const auto identity=row.value("provider").toString(row.value("source").toString())+"|"+
        row.value("server").toString()+"|"+row.value("account").toString()+"|"+
        row.value("id").toString(row.value("uri").toString());
    if(identity!=id)return false;
  }else if(table=="listens"){
    if(!row.value("key").isString()||!row.value("at").isDouble()||
       !row.value("ms").isDouble()||!row.value("play").isBool()||
       row.value("ms").toDouble()<0||row.value("ms").toDouble()>86400000)return false;
  }else if(table=="favorites"){
    if(row.value("key").toString()!=id||row.value("position").toInt(-1)<0)return false;
  }else if(table=="playlists"){
    if(row.value("id").toString()!=id||row.value("position").toInt(-1)<0||
       !row.value("tracks").isArray()||row.value("tracks").toArray().size()>1000||
       row.value("cover").toString().size()>262200)return false;
  }
  if(table=="playlists"&&!writePlaylistArtwork(db,id,row))return false;
  values<<json(row);
  const auto add=[&](const QString &name,const QVariant &value){columns<<name;values<<value;};
  if(table=="tracks"){
    for(const auto field:{"provider","title","artist","genre"})add(field,row.value(field).toString());
  }else if(table=="listens"){
    add("track_id",row.value("key").toString());
    add("started_at",row.value("at").toInteger());
    add("listened_ms",row.value("ms").toInteger());
    add("qualified",row.value("play").toBool());
  }else if(table=="favorites"||table=="playlists"){
    add("position",row.value("position").toInt());
    if(table=="playlists")add("name",row.value("name").toString());
  }
  q.prepare("INSERT INTO "+table+" ("+columns.join(',')+") VALUES ("+
            QStringList(columns.size(),"?").join(',')+")");
  for(const auto &value:values)q.addBindValue(value);
  const auto exec=[&]{
    if(q.exec())return true;
    if(q.lastError().nativeErrorCode().toInt()==13)error=QStringLiteral("Armazenamento insuficiente");
    return false;
  };
  if(!exec())return false;
  if(table!="playlists")return true;
  q.prepare("INSERT INTO playlist_items VALUES (?,?,?)");
  int position=0;
  for(const auto track:row.value("tracks").toArray()){
    if(!track.isString()||track.toString().isEmpty())return false;
    q.bindValue(0,id);
    q.bindValue(1,position++);
    q.bindValue(2,track.toString());
    if(!exec())return false;
  }
  return true;
}
}

bool personal::writeBackup(const QString &path,QIODevice &output,const QString &module,QString &error,
                           const BackupProgress &progress) {
  error.clear();
  QCryptographicHash hash(QCryptographicHash::Sha256);
  QJsonObject counts;
  qint64 bytes=0;
  const auto write=[&](const QJsonObject &row,bool includeInHash){
    const auto line=json(row)+'\n';
    if(line.size()>maximumBackupRow){error=QStringLiteral("Registro excede 8 MiB no backup");return false;}
    if(output.write(line)!=line.size()){error=output.errorString();return false;}
    if(includeInHash)hash.addData(line);
    bytes+=line.size();
    if(progress&&!progress(bytes)){error=QStringLiteral("Backup cancelado");return false;}
    return true;
  };
  if(!write({{"format",backupFormat},{"version",2},{"module",module}},true))return false;
  const bool ok=database(path,[&](auto &db){
    if(!db.transaction())return false;
    for(const auto &table:backupTables){
      QSqlQuery q(db);
      q.setForwardOnly(true);
      const auto query=table=="playlists"?playlistWithArtwork+" ORDER BY p.id":"SELECT id,json FROM "+table+" ORDER BY id";
      if(!q.exec(query))return false;
      qint64 count=0;
      while(q.next()){
        auto row=readObject(q.value(1).toByteArray());
        if(table=="playlists"&&!q.isNull(2))row["cover"]=q.value(2).toString();
        if(row.isEmpty() && table!="settings")return false;
        if(!write({{"table",table},{"id",q.value(0).toString()},{"row",row}},true))return false;
        ++count;
      }
      if(q.lastError().isValid())return false;
      if(table=="settings"&&count==0){
        if(!write({{"table",table},{"id","preferences"},{"row",QJsonObject{}}},true))return false;
        count=1;
      }
      counts[table]=count;
    }
    return db.commit();
  },true);
  if(!ok){
    if(error.isEmpty())error=QStringLiteral("Falha ao ler o SQLite para exportar o backup");
    return false;
  }
  return write({{"counts",counts},{"sha256",QString::fromLatin1(hash.result().toHex())}},false);
}

bool personal::readBackup(const QString &path,QIODevice &input,const QString &module,QString &error,
                          const BackupProgress &progress) {
  error.clear();
  QCryptographicHash hash(QCryptographicHash::Sha256);
  auto line=input.readLine(maximumBackupRow+1);
  const auto header=readObject(line);
  if(header.value("format")!=backupFormat||header.value("version")!=2||header.value("module")!=module){
    error=QStringLiteral("Backup incompatível com este player");
    return false;
  }
  hash.addData(line);
  QJsonObject counts;
  for(const auto &table:backupTables)counts[table]=0;
  qint64 bytes=line.size();
  const auto epoch=QUuid::createUuid().toString();
  const bool ok=database(path,[&](auto &db){
    if(!db.transaction())return false;
    const auto read=[&]{
      for(const auto &table:QStringList{"playlist_items","playlist_artwork","artwork","settings","tracks","listens","favorites","playlists"}){
        QSqlQuery q(db);
        if(!q.exec("DELETE FROM "+table))return false;
      }
      int previousTable=-1;
      while(!input.atEnd()){
        line=input.readLine(maximumBackupRow+1);
        if(!line.endsWith('\n')||line.size()>maximumBackupRow){
          if(line.size()>maximumBackupRow)error=QStringLiteral("Registro excede 8 MiB no backup");
          return false;
        }
        bytes+=line.size();
        if(progress&&!progress(bytes)){error=QStringLiteral("Restauração cancelada");return false;}
        const auto record=readObject(line);
        if(record.contains("sha256")){
          return input.atEnd()&&counts.value("settings").toInt()==1&&
              record.value("counts").toObject()==counts&&
              record.value("sha256").toString()==QString::fromLatin1(hash.result().toHex());
        }
        const auto table=record.value("table").toString();
        const auto index=backupTables.indexOf(table);
        const auto id=record.value("id").toString();
        if(index<0||index<previousTable||id.isEmpty()||!record.value("row").isObject())return false;
        if(!insertBackupRow(db,table,id,record.value("row").toObject(),error,epoch))return false;
        previousTable=int(index);
        counts[table]=counts.value(table).toInteger()+1;
        hash.addData(line);
      }
      return false;
    };
    if(read()&&db.commit())return true;
    db.rollback();
    return false;
  });
  if(!ok&&error.isEmpty())error=QStringLiteral("Backup corrompido ou incompleto. A biblioteca anterior foi preservada.");
  return ok;
}
