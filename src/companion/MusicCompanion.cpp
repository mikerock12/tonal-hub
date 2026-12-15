#include <QBuffer>
#include <QFileInfo>
#include "MusicCompanion.h"
#include "GenreNormalizer.hpp"
#include "LyricsProviders.h"
#include "lyrics/LyricsService.h"
#include "PersonalDatabase.h"
#include "insights/TinyMusicModel.h"
#include <QCoreApplication>
#include <QPointer>
#include "NetworkDeadline.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrlQuery>
#include <QUuid>
#include <QTimeZone>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace {
QString norm(QString s){s=s.normalized(QString::NormalizationForm_D).remove(QRegularExpression("[\\x{0300}-\\x{036f}]")).toLower();return s.replace(QRegularExpression("[^\\p{L}\\p{N}]+")," ").simplified();}
QJsonObject rules(){static auto r=[] {QFile f(":/companion/resources/music-rules.json");f.open(QIODevice::ReadOnly);return QJsonDocument::fromJson(f.readAll()).object();}();return r;}
QString shortText(QString s,int size=300){return s.trimmed().left(size);}
QUrl url(const QString &base,const QVariantMap &q){QUrl u(base);QUrlQuery query;for(auto it=q.begin();it!=q.end();++it)query.addQueryItem(it.key(),it.value().toString());u.setQuery(query);return u;}
}
MusicCompanion::MusicCompanion(QObject *parent,const QString &root):QObject(parent){
  m_viewMode=tonal::lyrics::service::viewMode();
  QString folder=root.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/personal":root;QDir().mkpath(folder);m_path=folder+"/music-library.sqlite";m_stories=new LocalStories(folder+"/stories",this);
  m_data=personal::load(m_path);*m_written=m_data;
  if(m_data.isEmpty()){QFile f(folder+"/library-v1.json");if(f.open(QIODevice::ReadOnly)&&f.size()<=8*1024*1024)m_data=QJsonDocument::fromJson(f.readAll()).object();}
  m_disk=new QObject;m_disk->moveToThread(&m_diskThread);connect(&m_diskThread,&QThread::finished,m_disk,&QObject::deleteLater);m_diskThread.start();
  m_saveTimer.setSingleShot(true);m_saveTimer.setInterval(750);connect(&m_saveTimer,&QTimer::timeout,this,&MusicCompanion::flush);m_clock.start();
  m_backupTimer.setInterval(250);
  connect(&m_backupTimer,&QTimer::timeout,this,&MusicCompanion::backupChanged);
}
MusicCompanion::~MusicCompanion(){cancelBackup();checkpoint();flush();QMetaObject::invokeMethod(m_disk,[]{},Qt::BlockingQueuedConnection);m_diskThread.quit();m_diskThread.wait();}
void MusicCompanion::save(){++m_revision;m_saveTimer.start();emit changed();}
void MusicCompanion::flush(){
  if(m_restoring)return;
  persist([this](bool ok){
    if(!ok)emit message(m_storageError.isEmpty()?QStringLiteral("Não foi possível gravar a biblioteca. Confira o espaço de armazenamento."):m_storageError);
  });
}
void MusicCompanion::persist(std::function<void(bool)> done){
  if(m_restoring){done(false);return;}
  m_saveTimer.stop();
  const auto data=m_data;
  const auto path=m_path;
  auto written=m_written;
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,data,path,written,done]{
    const bool ok=personal::save(path,data,*written);
    const auto error=personal::writeError();
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,done,ok,error,data]{
      if(!self)return;
      if(ok && data.value("libraryEpoch")==self->m_data.value("libraryEpoch"))
        self->acknowledgeLibrary(data);
      self->m_storageError=error;
      done(ok);
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
}

void MusicCompanion::acknowledgeLibrary(const QJsonObject &state){
  const auto written=state.value("tracks").toObject();
  auto pending=m_data.value("tracks").toObject();
  for(auto it=written.constBegin();it!=written.constEnd();++it)
    if(pending.value(it.key())==it.value())pending.remove(it.key());
  m_data["tracks"]=pending;
  auto playlists=m_data.value("playlists").toArray();
  QHash<QString,QJsonObject> confirmed;
  for(const auto value:state.value("playlists").toArray()){
    const auto row=value.toObject();
    if(row.contains("tracks"))confirmed.insert(row.value("id").toString(),row);
  }
  for(qsizetype i=0;i<playlists.size();++i){
    const auto row=playlists[i].toObject();
    const auto id=row.value("id").toString();
    if(confirmed.contains(id)&&confirmed.value(id)==row)
      playlists[i]=QJsonObject{{"id",id},{"name",row.value("name")}};
  }
  m_data["playlists"]=playlists;
}
QJsonObject MusicCompanion::storedTracks(const QStringList &ids) const{
  const auto pending=m_data.value("tracks").toObject();
  QJsonObject result;
  QStringList missing;
  for(const auto &id:ids){
    if(pending.contains(id))result[id]=pending.value(id);
    else if(const auto cached=m_trackCache.object(id))result[id]=*cached;
    else missing<<id;
  }
  const auto persisted=personal::tracksById(m_path,missing);
  for(auto it=persisted.constBegin();it!=persisted.constEnd();++it){
    result[it.key()]=it.value();
    m_trackCache.insert(it.key(),new QJsonObject(it.value().toObject()));
  }
  return result;
}
QJsonObject MusicCompanion::storedTrack(const QString &id) const{
  return storedTracks({id}).value(id).toObject();
}
void MusicCompanion::rememberTrack(const QString &id,const QJsonObject &track){
  auto pending=m_data.value("tracks").toObject();
  pending[id]=track;
  m_data["tracks"]=pending;
  m_trackCache.insert(id,new QJsonObject(track));
}
QJsonObject MusicCompanion::recentState() const{
  auto state=m_data;
  QSet<QString> ids;
  for(const auto event:state.value("events").toArray())ids.insert(event.toObject().value("key").toString());
  state["tracks"]=storedTracks(ids.values());
  return state;
}
QVariantList MusicCompanion::resolveTracks(const QJsonArray &keys) const{
  QStringList ids;
  for(const auto key:keys)ids<<key.toString();
  const auto tracks=storedTracks(ids);
  QVariantList result;
  for(const auto &id:ids)
    if(tracks.contains(id))result<<tracks.value(id).toObject().toVariantMap();
  return result;
}

void MusicCompanion::stageTracks(const QVariantList &values){
  auto pending=m_data.value("tracks").toObject();
  QStringList ids;
  for(const auto &value:values)ids<<key(safeTrack(value.toMap()));
  const auto previous=storedTracks(ids);
  for(qsizetype i=0;i<values.size();++i){
    const auto track=safeTrack(values[i].toMap());
    const auto &id=ids[i];
    auto stored=(pending.contains(id)?pending.value(id):previous.value(id)).toObject();
    for(auto it=track.cbegin();it!=track.cend();++it)
      if(it.value().typeId()!=QMetaType::QString || !it.value().toString().isEmpty())
        stored[it.key()]=QJsonValue::fromVariant(it.value());
    pending[id]=stored;
    m_trackCache.insert(id,new QJsonObject(stored));
  }
  m_data["tracks"]=pending;
}
void MusicCompanion::rememberTracks(const QVariantList &values){
  stageTracks(values);
  save();
  emit libraryChanged();
}
QString MusicCompanion::key(const QVariantMap &t){return t.value("provider",t.value("source")).toString()+"|"+t.value("server").toString()+"|"+t.value("account").toString()+"|"+t.value("id",t.value("uri")).toString();}
QVariantMap MusicCompanion::safeTrack(const QVariantMap &t){
  QVariantMap r;for(auto name:{"provider","source","id","uri","title","artist","album","genre","image","artistId","albumId","genreSource","metadataSource","year","durationMs","playable","server","account","localFile"})if(t.contains(name))r[name]=t[name];
  if(!r.contains("provider"))r["provider"]=r.value("source");
  if(!r.contains("title"))r["title"]=t.value("name");
  QUrl stream(t.value("stream").toString());if(stream.scheme()=="https"&&stream.userInfo().isEmpty()&&stream.query().isEmpty())r["stream"]=stream.toString();
  for(auto name:{"provider","id","uri","title","artist","album","genre"})if(r.contains(name))r[name]=shortText(r[name].toString(),name==QString("id")?1024:300);
  if(r.contains("genre")&&!r["genre"].toString().isEmpty()){
    const auto parsed=tonal::data::normalizeGenreString(r["genre"].toString().toStdString(),r.value("genreSource").toString().toStdString());
    r["genre"]=QString::fromUtf8(parsed.legacyString.c_str());
    r["genreSchemaVersion"]=tonal::data::kGenreSchemaVersion;
    r["genreStatus"]=QString::fromLatin1(tonal::data::genreStatusId(parsed.status).data(),int(tonal::data::genreStatusId(parsed.status).size()));
  }
  return r;
}
void MusicCompanion::selectTrack(const QVariantMap &input){
  auto t=safeTrack(input);if(t.value("title").toString().isEmpty())return;QString id=key(t);auto old=storedTrack(id).toVariantMap();
  for(auto field:{"album","image","artistId","albumId","genre","genreSource","metadataSource"})if(t.value(field).toString().isEmpty()&&!old.value(field).toString().isEmpty())t[field]=old[field];
  for(auto name:{"tone","lyricsAnalyzed","topics","topicVersion"})if(old.contains(name))t[name]=old[name];
  bool different=id!=key(m_current);if(different){cancelArtistNotes();m_artistNotes.clear();emit artistNotesChanged();checkpoint();m_session=QUuid::createUuid().toString(QUuid::WithoutBraces);m_sessionMs=0;m_pendingMs=0;m_counted=false;m_position=0;m_playing=false;m_clock.restart();m_generation++;m_busy=false;m_lines.clear();m_source.clear();m_translation.reset();m_translationInfo.clear();m_lyricProviderId.clear();m_lyricSourceLabel.clear();m_lyricStatus="Busque a letra desta faixa • LRCLIB";emit lyricsChanged();}
  rememberTrack(id,QJsonObject::fromVariantMap(t));
  if(input.contains("embeddedLyrics"))t["embeddedLyrics"]=shortText(input.value("embeddedLyrics").toString(),65536);
  m_current=t;emit currentChanged();save();emit libraryChanged();
}
void MusicCompanion::pulse(bool playing,int position){
  qint64 wall=m_clock.restart();if(historyEnabled()&&!m_current.isEmpty()&&playing&&m_playing){qint64 delta=position-m_position;if(delta>0&&delta<5000){qint64 ms=std::min(std::clamp(wall,qint64(0),qint64(2000)),delta);m_pendingMs+=ms;m_sessionMs+=ms;if(m_pendingMs>=5000)checkpoint();}}
  int duration=m_current.value("durationMs").toInt();if(duration>1000&&m_position>=duration-1500&&position<1000&&m_counted){checkpoint();m_session=QUuid::createUuid().toString();m_sessionMs=0;m_counted=false;}
  m_position=position;m_playing=playing;if(!playing)checkpoint();
}
void MusicCompanion::checkpoint(){if(m_pendingMs<=0||m_current.isEmpty())return;auto events=m_data["events"].toArray();QJsonObject e;int index=-1;for(int i=events.size()-1;i>=0&&i>=events.size()-8;--i)if(events[i].toObject()["session"]==m_session){index=i;e=events[i].toObject();break;}
  int duration=m_current.value("durationMs").toInt();qint64 threshold=duration>0?std::min(30000,std::max(1000,duration/2)):30000;
  e["session"]=m_session;e["key"]=key(m_current);e["at"]=e.contains("at")?e["at"]:QJsonValue(QDateTime::currentMSecsSinceEpoch());e["ms"]=e["ms"].toDouble()+m_pendingMs;e["play"]=m_sessionMs>=threshold;m_counted=m_counted||e["play"].toBool();if(index<0)events.append(e);else events[index]=e;
  while(events.size()>10000)events.removeFirst();m_data["events"]=events;m_pendingMs=0;save();
}
bool MusicCompanion::liked(const QVariantMap &t) const{return m_data["favorites"].toArray().contains(key(t));}
QVariantList MusicCompanion::favorites() const{return resolveTracks(m_data.value("favorites").toArray());}
QVariantList MusicCompanion::playlists() const{return personal::playlistSummaries(m_data.value("playlists").toArray()).toVariantList();}
void MusicCompanion::favorite(const QVariantMap &t){bool on=!liked(t);if(t.value("provider").toString()=="Spotify"){emit spotifyFavoriteRequested(t,on);return;}setFavorite(t,on);}
void MusicCompanion::setFavorite(const QVariantMap &t,bool on){auto id=key(t);auto saved=storedTrack(id);auto clean=QJsonObject::fromVariantMap(safeTrack(t));for(auto it=clean.begin();it!=clean.end();++it)if(!it.value().isString()||!it.value().toString().isEmpty())saved[it.key()]=it.value();rememberTrack(id,saved);auto list=m_data["favorites"].toArray();for(int i=list.size()-1;i>=0;--i)if(list[i]==id)list.removeAt(i);if(on)list.prepend(id);m_data["favorites"]=list;save();emit libraryChanged();}
namespace {
QString collectionKey(const QVariantMap &item){return item.value("provider",item.value("source")).toString()+"|"+item.value("kind").toString()+"|"+item.value("id").toString();}
QJsonObject safeCollection(const QVariantMap &item){QJsonObject out;for(auto name:{"provider","source","id","kind","title","artist","image","detail","url"})if(item.contains(name))out[name]=shortText(item.value(name).toString(),name==QString("url")?1024:300);if(!out.contains("provider"))out["provider"]=out["source"];for(auto name:{"followers","playCount","favoriteCount","popularity"})if(item.contains(name))out[name]=std::max(-1,item.value(name).toInt());return out;}
}
bool MusicCompanion::collectionLiked(const QVariantMap &item) const{const auto id=collectionKey(item);for(auto value:m_data["collectionFavorites"].toArray())if(collectionKey(value.toObject().toVariantMap())==id)return true;return false;}
void MusicCompanion::favoriteCollection(const QVariantMap &item){const auto id=collectionKey(item);if(item.value("id").toString().isEmpty()||!QStringList{"artist","album","playlist"}.contains(item.value("kind").toString()))return;const bool on=!collectionLiked(item);auto list=m_data["collectionFavorites"].toArray();for(int i=list.size()-1;i>=0;--i)if(collectionKey(list[i].toObject().toVariantMap())==id)list.removeAt(i);if(on){if(list.size()>=500)list.removeLast();list.prepend(safeCollection(item));}m_data["collectionFavorites"]=list;save();}
QVariantList MusicCompanion::collectionFavorites() const{return m_data["collectionFavorites"].toArray().toVariantList();}
QString MusicCompanion::createPlaylist(const QString &name){if(name.trimmed().isEmpty()||playlists().size()>=100)return {};auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);auto list=m_data["playlists"].toArray();list.append(QJsonObject{{"id",id},{"name",shortText(name,100)},{"tracks",QJsonArray{}}});m_data["playlists"]=list;save();emit libraryChanged();return id;}
// Text to Tonalify audit: requested reference, chosen URI, decision code and reason (no tokens, no lyrics).
QString MusicCompanion::storageFolder() const{return QFileInfo(m_path).absolutePath();}
QJsonArray MusicCompanion::safeImportAudit(const QJsonArray &input){
  QJsonArray out;for(auto v:input){if(!v.isObject()||out.size()>=500)continue;const auto o=v.toObject();QJsonObject e;
    for(auto name:{"requested","reason"})e[name]=shortText(o[name].toString(),300);
    e["match"]=o["match"].toString().left(40);const auto uri=o["uri"].toString();if(uri.startsWith("spotify:track:")&&uri.size()<=64)e["uri"]=uri;e["manual"]=o["manual"].toBool();out.append(e);}
  return out;
}
QString MusicCompanion::importPlaylist(const QString &name,const QString &description,const QString &cover,
                                      const QVariantList &input,const QVariantList &audit,const QString &draftId,const QString &targetId){
  if(m_restoring)return {};
  const auto id=draftId.isEmpty()?QUuid::createUuid().toString(QUuid::WithoutBraces):draftId;
  if(!playlistRecord(id).isEmpty())return id;
  if(name.trimmed().isEmpty()||playlists().size()>=100||input.isEmpty()||input.size()>500||cover.size()>262200)return {};
  for(const auto &value:input)
    if(!value.toMap().value("uri").toString().startsWith("spotify:track:"))return {};
  QJsonArray entries;
  for(const auto &value:input)entries.append(key(safeTrack(value.toMap())));
  QJsonObject row{{"id",id},{"name",name.trimmed().left(100)},{"description",description.left(300)},
                  {"cover",cover},{"tracks",entries},{"importSource","Text to Tonalify"},
                  {"importAudit",safeImportAudit(QJsonArray::fromVariantList(audit))}};
  if(!targetId.isEmpty()){
    row["spotifyId"]=targetId;
    row["appendMode"]=true;
    row["appendBase"]=QJsonArray{};
    row["appendBaseReady"]=false;
    row["syncedCount"]=0;
    row["cloudComplete"]=false;
    row["cloudUncertain"]=false;
    row["coverSynced"]=true;
  }
  stageTracks(input);
  auto list=m_data.value("playlists").toArray();
  list.append(row);
  m_data["playlists"]=list;
  save();
  emit libraryChanged();
  return id;
}
QJsonObject MusicCompanion::playlistRecord(const QString &id) const{
  for(const auto value:m_data.value("playlists").toArray()){
    const auto row=value.toObject();
    if(row.value("id").toString()==id)
      return row.contains("tracks")?row:personal::playlistById(m_path,id);
  }
  return {};
}
void MusicCompanion::putPlaylist(const QString &id,const QJsonObject &record){
  auto list=m_data.value("playlists").toArray();
  for(qsizetype i=0;i<list.size();++i){
    if(list[i].toObject().value("id").toString()!=id)continue;
    list[i]=record;
    m_data["playlists"]=list;
    save();
    emit libraryChanged();
    return;
  }
}
QVariantMap MusicCompanion::playlistDetails(const QString &id) const{return playlistRecord(id).toVariantMap();}
void MusicCompanion::updatePlaylistDetails(const QString &id,const QVariantMap &patch){
  auto playlist=playlistRecord(id);
  if(playlist.isEmpty())return;
  for(const auto key:{"spotifyId","syncedCount","cloudUncertain","spotifyPublic","cloudComplete","coverSynced","appendMode","appendBase","appendBaseReady"})
    if(patch.contains(key))playlist[key]=QJsonValue::fromVariant(patch[key]);
  putPlaylist(id,playlist);
  flush();
}
void MusicCompanion::renamePlaylist(const QString &id,const QString &name){
  if(name.trimmed().isEmpty())return;
  auto playlist=playlistRecord(id);
  if(playlist.isEmpty())return;
  playlist["name"]=shortText(name,100);
  putPlaylist(id,playlist);
}
void MusicCompanion::deletePlaylist(const QString &id){
  auto list=m_data.value("playlists").toArray();
  for(qsizetype i=list.size()-1;i>=0;--i)
    if(list[i].toObject().value("id").toString()==id)list.removeAt(i);
  m_data["playlists"]=list;
  save();
  emit libraryChanged();
}
void MusicCompanion::addToPlaylist(const QString &id,const QVariantMap &track){
  if(track.isEmpty())return;
  auto playlist=playlistRecord(id);
  if(playlist.isEmpty())return;
  auto entries=playlist.value("tracks").toArray();
  const auto identity=key(safeTrack(track));
  if(!entries.contains(identity)&&entries.size()<1000)entries.append(identity);
  stageTracks({track});
  playlist["tracks"]=entries;
  putPlaylist(id,playlist);
}
void MusicCompanion::removeFromPlaylist(const QString &id,int row){
  auto playlist=playlistRecord(id);
  auto entries=playlist.value("tracks").toArray();
  if(row<0||row>=entries.size())return;
  entries.removeAt(row);
  playlist["tracks"]=entries;
  putPlaylist(id,playlist);
}
QVariantList MusicCompanion::playlistTracks(const QString &id) const{
  return resolveTracks(playlistRecord(id).value("tracks").toArray());
}
namespace {
bool pendingCollection(const QJsonObject &state,const QString &playlist,QJsonArray &keys){
  if(playlist.isEmpty()){
    keys=state.value("favorites").toArray();
    return true;
  }
  for(const auto value:state.value("playlists").toArray()){
    const auto row=value.toObject();
    if(row.value("id").toString()==playlist&&row.contains("tracks")){
      keys=row.value("tracks").toArray();
      return true;
    }
  }
  return false;
}
QStringList collectionWindow(const QString &path,const QString &playlist,QJsonArray keys,bool pending,
                             int start,int limit,bool shake,int seed,QList<int> *positions=nullptr){
  QStringList result;
  if(!pending&&!shake){
    for(const auto key:personal::playlistKeys(path,playlist,start,limit)){
      if(positions)positions->append(start+result.size());
      result<<key.toString();
    }
    return result;
  }
  if(!pending)keys=personal::playlistKeys(path,playlist,0,1000);
  if(!shake){
    for(int i=start;i<std::min<int>(keys.size(),start+limit);++i){
      result<<keys[i].toString();
      if(positions)positions->append(i);
    }
    return result;
  }
  QList<int> order(keys.size());
  std::iota(order.begin(),order.end(),0);
  std::mt19937 random(static_cast<unsigned int>(seed));
  std::shuffle(order.begin(),order.end(),random);
  for(int i=start;i<std::min<int>(keys.size(),start+limit);++i){
    result<<keys[order[i]].toString();
    if(positions)positions->append(order[i]);
  }
  return result;
}
QVariantList collectionRows(const QString &path,const QStringList &ids,const QJsonObject &pending,int position,const QList<int> &positions={}){
  const auto tracks=personal::tracksById(path,ids);
  QVariantList rows;
  for(int i=0;i<ids.size();++i){
    const auto row=(pending.contains(ids[i])?pending.value(ids[i]):tracks.value(ids[i])).toObject();
    if(row.isEmpty())continue;
    auto track=row.toVariantMap();
    track["libraryPosition"]=position+i;
    track["sourcePosition"]=positions.isEmpty()?position+i:positions[i];
    rows.append(track);
  }
  return rows;
}
}
void MusicCompanion::requestLibraryPage(const QString &after,const QString &search,const QString &playlist,bool favorites,bool shake,int seed){
  const auto request=m_libraryRequest;
  const auto serial=++(*request);
  if(m_restoring)return;
  const bool collection=favorites||!playlist.isEmpty();
  const auto pendingTracks=m_data.value("tracks").toObject();
  if(!collection&&!pendingTracks.isEmpty())flush();
  const auto path=m_path;
  const auto query=search.trimmed().left(200);
  QJsonArray keys;
  const bool pending=collection&&pendingCollection(m_data,playlist,keys);
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,request,serial,path,after,query,pendingTracks,keys,collection,playlist,pending,shake,seed]{
    if(serial!=request->load())return;
    constexpr int pageSize=100;
    QVariantList rows;
    QString next;
    qint64 total=0;
    if(!collection){
      const auto page=personal::trackPage(path,after,query,pageSize+1);
      for(qsizetype i=0;i<std::min<qsizetype>(pageSize,page.size());++i)
        rows.append(page[i].toObject().value("track").toObject().toVariantMap());
      if(page.size()>pageSize)next=page[pageSize-1].toObject().value("key").toString();
      total=personal::trackCount(path);
    }else{
      const int start=std::max(0,after.toInt());
      QList<int> positions;
      auto ids=collectionWindow(path,playlist,keys,pending,start,pageSize+1,shake,seed,&positions);
      if(ids.size()>pageSize){ids.removeLast();next=QString::number(start+pageSize);}
      rows=collectionRows(path,ids,pendingTracks,start,positions);
      total=pending?keys.size():-1;
    }
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,serial,rows,next,total]{
      if(self&&serial==self->m_libraryRequest->load())emit self->libraryPageReady(rows,next,total);
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
}
void MusicCompanion::requestLibraryQueue(const QString &playlist,int position,bool shake,int seed){
  const auto serial=++m_libraryQueueRequest;
  if(position<0||m_restoring)return;
  QPointer<MusicCompanion> self(this);
  QJsonArray keys;
  const bool pending=pendingCollection(m_data,playlist,keys);
  auto tracks=m_data.value("tracks").toObject();
  auto path=m_path;
  QMetaObject::invokeMethod(m_disk,[self,serial,path,playlist,keys,pending,position,tracks,shake,seed]{
    const auto ids=collectionWindow(path,playlist,keys,pending,position,500,shake,seed);
    const auto rows=collectionRows(path,ids,tracks,position);
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,serial,rows]{
      if(self&&serial==self->m_libraryQueueRequest)emit self->libraryQueueReady(rows);
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
}

void MusicCompanion::setHistoryEnabled(bool on){checkpoint();m_data["history"]=on;m_clock.restart();save();}
void MusicCompanion::clearHistory(){m_data["historyEpoch"]=QUuid::createUuid().toString();m_data["historyClearedAt"]=double(QDateTime::currentMSecsSinceEpoch());m_pendingMs=0;m_sessionMs=0;m_counted=false;m_data["events"]=QJsonArray();save();}
void MusicCompanion::setBackground(const QString &s){if(QStringList{"Aurora","Ondas","Espectro","Capa","Foto","Sem animação","Estrelas","Chuva","Orbitas","Pulso","Grade","Halloween","Bruxas","Monstros","Vampiros","Natal","Neve","Lareira","Virada no Guaíba","Reflexos de ouro"}.contains(s)){m_data["background"]=s;save();}}
QVariantMap MusicCompanion::lyricProviders() const{
  auto cfg=tonal::lyrics::ProviderConfig::load();
  auto saved=m_data.value("lyricProviders").toObject();
  if(!saved.isEmpty())cfg=tonal::lyrics::ProviderConfig::fromVariantMap(saved.toVariantMap());
  return cfg.toVariantMap();
}
void MusicCompanion::setLyricProvider(const QString &id,bool enabled){
  auto map=lyricProviders();if(!map.contains(id))return;
  map[id]=enabled;
  const auto cfg=tonal::lyrics::ProviderConfig::fromVariantMap(map);
  cfg.save();
  m_data["lyricProviders"]=QJsonObject::fromVariantMap(cfg.toVariantMap());
  save();
}
void MusicCompanion::resetChristmasLyricPreset(){
  auto s=lyricStyle();
  s["lyricFont"]=QStringLiteral("Sans");s["translationFont"]=QStringLiteral("Sans");
  s["lyricColor"]=QStringLiteral("#FFF4E2");s["translationColor"]=QStringLiteral("#F2D69C");
  s["lyricOutlineColor"]=QStringLiteral("#3A0B0F");s["translationOutlineColor"]=QStringLiteral("#3A0B0F");
  s["lyricEffect"]=QStringLiteral("Sombra");s["translationEffect"]=QStringLiteral("Normal");
  s["lyricBold"]=true;s["lyricItalic"]=false;s["translationBold"]=false;s["translationItalic"]=false;
  s["lyricSize"]=27;s["translationSize"]=19;
  m_data["lyricStyle"]=QJsonObject::fromVariantMap(s);
  save();
}
void MusicCompanion::setPhoto(const QString &s){QUrl u(s);if(u.isLocalFile()||u.scheme()=="https"){m_data["photo"]=s;save();}}
void MusicCompanion::setGenre(const QString &g){auto t=m_current;t["genre"]=shortText(g,80);selectTrack(t);updateTone();}
void MusicCompanion::editMetadata(const QString &title,const QString &artist){auto t=m_current;t["title"]=shortText(title);t["artist"]=shortText(artist);selectTrack(t);m_generation++;m_lines.clear();m_source.clear();m_translation.reset();m_translationInfo.clear();m_busy=false;emit lyricsChanged();}
QVariantMap MusicCompanion::tone(const QString &text,const QString &genre){QVariantMap out;auto defs=rules()["tones"].toObject();QString g=norm(genre);auto words=norm(text).split(' ',Qt::SkipEmptyParts);for(auto it=defs.begin();it!=defs.end();++it){auto d=it.value().toObject();QSet<QString> lex;for(auto v:d["words"].toArray())lex.insert(norm(v.toString()));int count=0;for(auto w:words)if(lex.contains(w))count++;double genrePoints=0;for(auto v:d["genres"].toArray())if(g.contains(norm(v.toString())))genrePoints=1;out[it.key()]=std::min(10.,double(count))+genrePoints;}return out;}
void MusicCompanion::updateTone(){if(m_current.isEmpty())return;QString text;for(auto v:m_lines)text+=v.toMap()["text"].toString()+"\n";auto t=m_current;t["tone"]=tone(text,t["genre"].toString());t["lyricsAnalyzed"]=!text.trimmed().isEmpty();if(!text.trimmed().isEmpty()){m_stories->capture(m_current,text);auto probabilities=tonal::muse::analyze(norm(text).toStdString());QVariantMap topics;for(int i=0;i<tonal::muse::labelsCount;++i)topics[tonal::muse::labels()[i]]=double(probabilities[i]);t["topics"]=topics;t["topicVersion"]=1;}else{t.remove("topics");t.remove("topicVersion");}rememberTrack(key(t),QJsonObject::fromVariantMap(t));m_current=t;emit currentChanged();save();emit libraryChanged();}
// 0.24.0: o mesmo leitor LRC do núcleo compartilhado (src/lyrics). [offset:+N] adianta a letra N ms
// (padrão LRC); marcas por palavra viram texto; linhas sem tempo saem da letra sincronizada.
QVariantList MusicCompanion::parseLyrics(const QString &text){
  const auto parsed=tonal::lyrics::engine::parseLyrics(text.left(100000).toStdString());
  QVariantList rows;rows.reserve(qsizetype(parsed.lines.size()));
  for(const auto &l:parsed.lines)rows<<QVariantMap{{"time",parsed.synced?l.startMs:-1},{"text",QString::fromStdString(l.text)}};
  return rows;
}
void MusicCompanion::get(const QUrl &u,std::function<void(int,const QJsonDocument &)> done,std::function<bool()> active){
  if(active&&!active())return;
  // All MusicBrainz consumers in this process share the service's rate limit.
  static qint64 nextMusicBrainz=0;static QElapsedTimer musicBrainzClock;if(!musicBrainzClock.isValid())musicBrainzClock.start();
  if(u.host()=="musicbrainz.org"){auto now=musicBrainzClock.elapsed();if(now<nextMusicBrainz){QTimer::singleShot(int(std::min(30000LL,nextMusicBrainz-now)),this,[this,u,done,active]{get(u,done,active);});return;}nextMusicBrainz=now+1250;}
  QNetworkRequest req(u);if(u.host()=="translate.googleapis.com")req.setAttribute(QNetworkRequest::Http2AllowedAttribute,false);req.setHeader(QNetworkRequest::UserAgentHeader,"TonalHub/0.8.0 (https://github.com/mikerock12/tonal-hub)");req.setTransferTimeout(12000);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);auto *r=m_net.get(req);setReplyDeadline(r,20000);connect(r,&QNetworkReply::readyRead,r,[r]{if(r->bytesAvailable()>1024*1024)r->abort();});connect(r,&QNetworkReply::finished,this,[r,done,active]{auto bytes=r->readAll();int status=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();if(r->url().host()=="musicbrainz.org"&&(status==429||status==503)){int seconds=r->rawHeader("Retry-After").toInt();nextMusicBrainz=musicBrainzClock.elapsed()+1000LL*(seconds>0?std::clamp(seconds,1,120):30);}r->deleteLater();if(!active||active())done(bytes.size()>1024*1024?0:status,QJsonDocument::fromJson(bytes));});}
void MusicCompanion::fetchLyrics(){m_lyricRetryCount=0;fetchLyricsAttempt();}
void MusicCompanion::fetchLyricsAttempt(){
  if(m_current.isEmpty())return;
  QString k=key(m_current);if(k!=m_lyricRetryKey){m_lyricRetryKey=k;m_lyricRetryCount=0;}
  if(m_lyricCache.contains(k)){
    const QString prov=m_lyricProviderCache.value(k,QStringLiteral("LRCLIB"));
    m_lyricProviderId=m_lyricProviderIdCache.value(k,QStringLiteral("lrclib"));m_lyricSourceLabel=prov;
    setSourceLines(tonal::lyrics::service::linesFromVariant(m_lyricCache[k]));
    m_lyricSourceInfo=m_lyricSourceInfoCache.value(k);
    m_lyricStatus=prov+" • letra em cache nesta sessão";updateTone();emit lyricsChanged();return;
  }
  const auto cfg=tonal::lyrics::ProviderConfig::fromVariantMap(lyricProviders());
  // 0. Arquivo local (.lrc / .txt ao lado da música ou tag embutida), sem rede.
  const QString localPath=m_current.value("localFile").toString();
  if(cfg.localSidecar&&!localPath.isEmpty()){
    const auto local=tonal::lyrics::tryLocalSidecar(localPath);
    if(local.found){
      acceptLyrics(QJsonObject{{"syncedLyrics",local.syncedLyrics},{"plainLyrics",local.plainLyrics},{"instrumental",false}},local.providerLabel,QStringLiteral("local"));
      return;
    }
  }
  const QString embedded=m_current.value("embeddedLyrics").toString().trimmed();
  if(cfg.localSidecar&&tonal::lyrics::hasUsableLyrics(embedded)){
    const bool hasStamp=QRegularExpression(QStringLiteral(R"(\[\d{1,3}:\d{2})")).match(embedded).hasMatch();
    acceptLyrics(QJsonObject{{"syncedLyrics",hasStamp?embedded:QString()},{"plainLyrics",hasStamp?QString():embedded},{"instrumental",false}},QStringLiteral("Tag embutida (local)"),QStringLiteral("local"));
    return;
  }
  int generation=++m_generation;m_busy=true;m_lines.clear();m_source.clear();m_translation.reset();m_translationInfo.clear();
  m_lyricStatus=cfg.lrclib?QStringLiteral("Buscando letra no LRCLIB…"):QStringLiteral("Buscando letra nas fontes alternativas…");emit lyricsChanged();
  tonal::lyrics::LyricsTrack track;
  track.title=m_current.value("title").toString();track.artist=m_current.value("artist").toString();
  track.album=m_current.value("album").toString();track.durationMs=m_current.value("durationMs").toInt();
  track.isrc=m_current.value("isrc").toString();track.releaseDate=m_current.value("releaseDate").toString();
  tonal::lyrics::service::lookup(&m_net,this,track,cfg,[this,generation]{return generation==m_generation;},
    [this,generation](const QString &status){if(generation!=m_generation)return;m_lyricStatus=status;emit lyricsChanged();},
    [this,generation](const tonal::lyrics::engine::LookupResult &r){
      if(generation!=m_generation)return;
      if(r.found){
        const QString text=QString::fromStdString(r.text);
        const QVariantMap info=tonal::lyrics::service::lookupInfo(r);
        acceptLyrics(QJsonObject{{"syncedLyrics",r.synced?text:QString()},{"plainLyrics",r.synced?QString():text},{"instrumental",r.instrumental}},
                     info.value("label").toString(),QString::fromStdString(r.providerId));
        m_lyricSourceInfo=info;m_lyricSourceInfoCache[key(m_current)]=info;emit lyricsChanged();
        return;
      }
      m_lyricSourceInfo=tonal::lyrics::service::lookupInfo(r); // só metadados: status e tentativas por fonte
      const bool outOfTime=r.detail=="time_budget"; // orçamento de 8 s esgotado: não repete a busca inteira
      if(!outOfTime&&r.status=="rate_limited"&&retryLyrics(429,generation))return;
      if(!outOfTime&&r.status=="unavailable"&&retryLyrics(503,generation))return;
      m_busy=false;
      m_lyricStatus=r.status=="rate_limited"?QStringLiteral("Serviço de letras com limite de uso agora. Tente novamente mais tarde ou importe TXT/LRC/SRT.")
          :r.status=="unavailable"?QStringLiteral("Serviços de letras temporariamente indisponíveis. Tente novamente ou importe TXT/LRC/SRT.")
          :QStringLiteral("Letra não encontrada nas fontes gratuitas. Use Buscar em outras fontes ou importe TXT/LRC/SRT.");
      emit lyricsChanged();
    });
}
bool MusicCompanion::retryLyrics(int status,int generation){
  if(!QList<int>{0,408,429,500,502,503,504}.contains(status)||m_lyricRetryCount>=2)return false;
  m_busy=true;m_lyricStatus="Serviço de letras ocupado • tentando novamente…";emit lyricsChanged();
  QTimer::singleShot(1500*(1<<m_lyricRetryCount++),this,[this,generation]{if(generation==m_generation)fetchLyricsAttempt();});return true;
}
void MusicCompanion::setSourceLines(std::vector<tonal::lyrics::engine::Line> lines){
  m_source=std::move(lines);m_translation.reset();m_translationInfo.clear();
  // Sem tradução as linhas ficam só com {time,text}: a tela e os testes comparam essa forma.
  QVariantList rows;rows.reserve(qsizetype(m_source.size()));
  for(const auto &l:m_source)rows<<QVariantMap{{"time",l.startMs},{"text",QString::fromStdString(l.text)}};
  m_lines=rows;
}
void MusicCompanion::acceptLyrics(const QJsonObject &o,const QString &providerLabel,const QString &providerId){
  m_lyricRetryCount=0;m_busy=false;
  const QString prov=providerLabel.isEmpty()?QStringLiteral("LRCLIB"):providerLabel;
  QString synced=o["syncedLyrics"].toString(),plain=o["plainLyrics"].toString();
  const bool instrumental=o["instrumental"].toBool();
  m_lyricSourceInfo=QVariantMap{{"providerId",providerId},{"label",prov}};
  setSourceLines(instrumental?std::vector<tonal::lyrics::engine::Line>{}:tonal::lyrics::service::linesFromVariant(parseLyrics(synced.isEmpty()?plain:synced)));
  m_lyricProviderId=providerId;m_lyricSourceLabel=prov;
  m_lyricStatus=instrumental?("Faixa instrumental • "+prov)
      :m_lines.isEmpty()?("Letra não disponível • "+prov)
      :synced.isEmpty()?(prov+" • sem tempos; rolagem manual")
      :(prov+" • letra sincronizada");
  if(m_lyricCache.size()>=30){const auto firstKey=m_lyricCache.begin().key();m_lyricCache.erase(m_lyricCache.begin());m_lyricProviderCache.remove(firstKey);m_lyricProviderIdCache.remove(firstKey);}
  const QString k=key(m_current);
  // Letras ficam só na memória desta sessão (nunca no banco ou no backup).
  m_lyricCache[k]=m_lines;m_lyricProviderCache[k]=prov;m_lyricProviderIdCache[k]=providerId;m_lyricSourceInfoCache[k]=m_lyricSourceInfo;
  updateTone();emit lyricsChanged();
}
void MusicCompanion::importLyrics(const QString &s,bool translation){
  if(translation){
    if(m_source.empty()){emit message("Carregue a letra antes de colar a tradução.");return;}
    auto t=tonal::lyrics::engine::importUserTranslation(m_source,s.left(100000).toStdString());
    if(t.status=="unavailable"){emit message("A tradução colada está vazia.");return;}
    ++m_generation;m_busy=false;applyTranslation(t);
    if(!t.unalignedText.empty())emit message("A tradução tem outro número de linhas: ficou como texto corrido, sem alinhamento por verso.");
  }else{
    ++m_generation;m_busy=false;setSourceLines(tonal::lyrics::service::linesFromVariant(parseLyrics(s)));
    m_lyricProviderId=QStringLiteral("local");m_lyricSourceLabel=QStringLiteral("Letra fornecida por você");
    m_lyricSourceInfo=QVariantMap{{"providerId",m_lyricProviderId},{"label",m_lyricSourceLabel}};
    m_lyricStatus="Letra fornecida por você";updateTone();
  }
  emit lyricsChanged();
}
bool MusicCompanion::importLyricsFile(const QUrl &file,bool translation){
  if(!file.isLocalFile()){emit message(QStringLiteral("Escolha um arquivo deste computador."));return false;}
  QFile f(file.toLocalFile());
  if(!f.open(QIODevice::ReadOnly)||f.size()>256*1024){emit message(QStringLiteral("Arquivo de letra ilegível ou maior que 256 KiB."));return false;}
  const QByteArray raw=f.readAll();
  const bool bom=raw.size()>=3&&uchar(raw[0])==0xEF&&uchar(raw[1])==0xBB&&uchar(raw[2])==0xBF;
  const QString text=QString::fromUtf8(bom?raw.mid(3):raw);
  if(text.trimmed().isEmpty()){emit message(QStringLiteral("O arquivo está vazio."));return false;}
  importLyrics(text,translation);return true;
}
bool MusicCompanion::useDisplayedLyrics(const QString &trackUri,const QVariantList &lines,const QString &providerId,const QString &providerLabel){
  // Translate exactly the version already on screen, preserving empty verses and LRC times.
  if(trackUri.isEmpty()||trackUri!=m_current.value("uri").toString()||lines.isEmpty()||lines.size()>3000)return false;
  QVariantList clean;qsizetype size=0;bool same=lines.size()==qsizetype(m_source.size());
  for(qsizetype i=0;i<lines.size();++i){
    const auto row=lines[i].toMap();const auto text=row.value("text").toString();size+=text.size();if(size>100000)return false;
    const auto time=row.value("time",-1).toInt();clean.append(QVariantMap{{"text",text},{"time",time}});
    same=same&&QString::fromStdString(m_source[size_t(i)].text)==text&&m_source[size_t(i)].startMs==time;
  }
  if(!providerId.isEmpty()){m_lyricProviderId=providerId;m_lyricSourceLabel=providerLabel;}
  if(same)return true; // Keep completed translations and any request already translating these lines.
  ++m_generation;m_busy=false;setSourceLines(tonal::lyrics::service::linesFromVariant(clean));
  if(m_lyricProviderId.isEmpty())m_lyricProviderId=QStringLiteral("lrclib");
  m_lyricStatus="Letra exibida • "+(m_lyricSourceLabel.isEmpty()?QStringLiteral("LRCLIB"):m_lyricSourceLabel);
  updateTone();emit lyricsChanged();return true;
}
void MusicCompanion::applyTranslation(const tonal::lyrics::engine::Translation &t){
  m_translation=t;
  m_lines=tonal::lyrics::service::displayRows(m_source,&*m_translation);
  m_translationInfo=tonal::lyrics::service::translationInfo(t);
  const QString label=QString::fromStdString(t.providerLabel);
  if(t.status=="ready"||t.status=="partial"){
    int translated=0,eligible=0;for(const auto &v:std::as_const(m_lines)){const auto row=v.toMap();if(row["text"].toString().isEmpty())continue;eligible++;if(!row["gap"].toBool())translated++;}
    m_lyricStatus=QStringLiteral("Tradução pt-BR • %1 • %2/%3 linhas%4").arg(QString::fromStdString(std::string(tonal::lyrics::engine::translationKindLabel(t.kind))))
        .arg(translated).arg(eligible).arg(t.status=="partial"?QStringLiteral(" • parcial: lacunas marcadas"):QString());
    if(!t.unalignedText.empty())m_lyricStatus=QStringLiteral("Tradução fornecida por você • sem alinhamento por verso");
  }else m_lyricStatus=m_translationInfo.value("statusLabel").toString();
  // Troca automática de serviço (ex.: cota diária do MyMemory esgotada -> Google): sempre informada.
  const QString notice=m_translationInfo.value("notice").toString();
  if(!notice.isEmpty()){m_lyricStatus+=QStringLiteral(" • ")+notice;emit message(notice);}
  emit translationProvidersChanged();
  Q_UNUSED(label)
}
void MusicCompanion::runTranslation(const QString &manualProvider){
  if(m_source.empty()||m_busy)return;
  m_busy=true;int g=++m_generation;
  m_lyricStatus=QStringLiteral("Traduzindo para pt-BR…");emit lyricsChanged();
  tonal::lyrics::service::TranslateOptions options;
  options.title=m_current.value("title").toString();options.artist=m_current.value("artist").toString();
  options.sourceProviderId=m_lyricProviderId.isEmpty()?QStringLiteral("lrclib"):m_lyricProviderId;
  options.manualProvider=manualProvider;
  tonal::lyrics::service::translate(&m_net,this,m_source,options,[this,g]{return g==m_generation;},
    [this,g](const QString &status){if(g!=m_generation)return;m_lyricStatus=status;emit lyricsChanged();},
    [this,g](const tonal::lyrics::engine::Translation &t){if(g!=m_generation)return;m_busy=false;applyTranslation(t);emit lyricsChanged();});
}
void MusicCompanion::translate(const QString &lang){
  if(m_lines.isEmpty()||m_busy)return;
  if(lang=="pt"){m_lyricStatus="A letra já está em português.";emit lyricsChanged();return;}
  // A tradução pronta desta versão da letra continua válida: trocar de modo não traduz de novo.
  if(m_translation&&m_translation->originalRevision==tonal::lyrics::engine::revisionOf(m_source)&&(m_translation->status=="ready"||m_translation->status=="not_needed"))return;
  runTranslation(tonal::lyrics::service::manualTranslationProvider());
}
void MusicCompanion::translateWith(const QString &providerId){
  if(m_source.empty())return;
  if(m_busy){++m_generation;m_busy=false;}
  m_translation.reset();
  runTranslation(providerId);
}
void MusicCompanion::setLyricViewMode(const QString &mode){
  if(mode==m_viewMode||!tonal::lyrics::engine::parseViewMode(mode.toStdString()))return;
  // Só muda a exibição: não toca na reprodução, na posição nem na letra carregada.
  m_viewMode=mode;tonal::lyrics::service::setViewMode(mode);emit lyricViewModeChanged();
}
QVariantList MusicCompanion::translationProviders() const{return tonal::lyrics::service::translationProviders();}
QString MusicCompanion::manualTranslationProvider() const{return tonal::lyrics::service::manualTranslationProvider();}
void MusicCompanion::setManualTranslationProvider(const QString &id){tonal::lyrics::service::setManualTranslationProvider(id);emit translationProvidersChanged();}
void MusicCompanion::setTranslationProvider(const QString &id,bool enabled){tonal::lyrics::service::setTranslationProvider(id,enabled);emit translationProvidersChanged();}
QVariantList MusicCompanion::lyricSourceRegistry() const{return tonal::lyrics::service::lyricSourceRegistry(tonal::lyrics::ProviderConfig::fromVariantMap(lyricProviders()));}
void MusicCompanion::testSources(){
  if(m_sourceTesting)return;
  m_sourceTesting=true;m_sourceTestResults.clear();emit sourceTestChanged();
  tonal::lyrics::LyricsTrack track;
  track.title=m_current.value("title").toString();track.artist=m_current.value("artist").toString();
  track.album=m_current.value("album").toString();track.durationMs=m_current.value("durationMs").toInt();
  track.isrc=m_current.value("isrc").toString();
  tonal::lyrics::service::testSources(&m_net,this,track,tonal::lyrics::ProviderConfig::fromVariantMap(lyricProviders()),
    [this](const QVariantList &rows){m_sourceTestResults=rows;m_sourceTesting=false;emit sourceTestChanged();emit translationProvidersChanged();});
}
QVariantList MusicCompanion::referenceLinks() const{
  tonal::lyrics::LyricsTrack track;track.title=m_current.value("title").toString();track.artist=m_current.value("artist").toString();
  std::vector<std::string> texts;for(const auto &l:m_source)texts.push_back(l.text);
  return tonal::lyrics::service::referenceLinks(track,QString::fromStdString(tonal::lyrics::engine::detectLanguage(texts)));
}

namespace {
QString module(){return QCoreApplication::applicationName()=="IndieTonal"?"indie":"tonalify";}
}
bool MusicCompanion::exportBackup(const QUrl &target){return exportFullBackup(target);}
bool MusicCompanion::exportFullBackup(const QUrl &target){
  if(m_backup||m_syncing||!target.isLocalFile())return false;
  const auto output=target.toLocalFile();
  const auto path=m_path;
  // Keep the managed SQLite files out of the file picker's write path.
  const auto cleanTarget=QFileInfo(output).absoluteFilePath();
  if(cleanTarget.compare(path,Qt::CaseInsensitive)==0||
     cleanTarget.compare(path+"-wal",Qt::CaseInsensitive)==0||
     cleanTarget.compare(path+"-shm",Qt::CaseInsensitive)==0)return false;
  checkpoint();
  const auto state=m_data;
  const auto written=m_written;
  const auto mod=module();
  const auto operation=m_backup=std::make_shared<BackupOperation>();
  m_backupTimer.start();
  emit backupChanged();
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,state,path,written,output,mod,operation]{
    QString error;
    QSaveFile file(output);
    bool ok=personal::save(path,state,*written);
    if(!ok)error=personal::writeError();
    if(ok&&!file.open(QIODevice::WriteOnly)){ok=false;error=file.errorString();}
    if(ok)ok=personal::writeBackup(path,file,mod,error,[operation](qint64 bytes){
      operation->bytes=bytes;
      return !operation->canceled;
    });
    if(ok&&!operation->canceled){
      ok=file.commit();
      if(!ok)error=file.error()==QFileDevice::ResourceError?QStringLiteral("Armazenamento insuficiente"):file.errorString();
    }else if(ok){
      ok=false;
      error=QStringLiteral("Backup cancelado");
    }
    const auto size=operation->bytes.load();
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,ok,size,error]{
      if(!self)return;
      self->m_backup.reset();
      self->m_backupTimer.stop();
      emit self->backupChanged();
      if(ok){
        self->m_data["lastBackupBytes"]=size;
        self->m_data["lastBackupAt"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        self->save();
      }
      emit self->message(ok?"Backup completo salvo fora do aplicativo.":
          (error.isEmpty()?QStringLiteral("Não foi possível salvar o backup completo."):error));
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
  return true;
}
QJsonObject MusicCompanion::validateBackup(const QJsonObject &doc,const QString &mod,QString &error){auto data=doc["data"].toObject();
  if(doc["format"]!="tonal-personal-backup"||doc["version"]!=1||doc["module"]!=mod||!data["tracks"].isObject()||data["tracks"].toObject().size()>100000||data["events"].toArray().size()>250000||data["playlists"].toArray().size()>100){error=("Backup incompatível. Use um backup deste player (Tonalify ou IndieTonal).");return {};}
  QJsonObject clean,tracks;auto imported=data["tracks"].toObject();
  for(auto it=imported.begin();it!=imported.end();++it){auto raw=it.value().toObject();auto t=safeTrack(raw.toVariantMap());if(key(t)!=it.key()){error=("Backup com identificação de faixa inválida.");return {};}auto row=QJsonObject::fromVariantMap(t);row["lyricsAnalyzed"]=raw["lyricsAnalyzed"].toBool();QJsonObject tone;auto scores=raw["tone"].toObject();for(auto i=scores.begin();i!=scores.end();++i)if(QStringList{"intenso","contemplativo","afetivo","festivo"}.contains(i.key()))tone[i.key()]=std::clamp(i.value().toDouble(),0.,11.);row["tone"]=tone;QJsonObject topics;for(auto label:tonal::muse::labels())if(raw["topics"].toObject().contains(label))topics[label]=std::clamp(raw["topics"].toObject()[label].toDouble(),0.,1.);row["topics"]=topics;row["topicVersion"]=1;tracks[it.key()]=row;}
  clean["tracks"]=tracks;QJsonArray favorites,playlists,events;
  for(auto k:data["favorites"].toArray())if(k.isString()&&tracks.contains(k.toString()))favorites.append(k);clean["favorites"]=favorites;
  QJsonArray collections;QSet<QString> collectionIds;for(auto value:data["collectionFavorites"].toArray()){auto raw=value.toObject().toVariantMap();auto id=collectionKey(raw);auto kind=raw.value("kind").toString();if(raw.value("id").toString().isEmpty()||!QStringList{"artist","album","playlist"}.contains(kind)||collectionIds.contains(id)||collections.size()>=500)continue;collectionIds.insert(id);collections.append(safeCollection(raw));}clean["collectionFavorites"]=collections;
  for(auto value:data["playlists"].toArray()){auto raw=value.toObject();if(raw["id"].toString().isEmpty())return {};QJsonObject p{{"id",raw["id"].toString().left(100)},{"name",raw["name"].toString().left(100)}};QJsonArray entries;for(auto k:raw["tracks"].toArray())if(k.isString()&&tracks.contains(k.toString())&&entries.size()<1000)entries.append(k);p["tracks"]=entries;p["description"]=raw["description"].toString().left(300);auto cover=raw["cover"].toString();if(cover.startsWith("data:image/jpeg;base64,")&&cover.size()<=262200)p["cover"]=cover;for(auto k:{"spotifyId","syncedCount","cloudUncertain","spotifyPublic","cloudComplete","coverSynced","importSource","appendMode","appendBase","appendBaseReady"})if(raw.contains(k))p[k]=raw[k];if(raw["importAudit"].isArray())p["importAudit"]=safeImportAudit(raw["importAudit"].toArray());playlists.append(p);}clean["playlists"]=playlists;
  for(auto value:data["events"].toArray()){auto raw=value.toObject();if(!tracks.contains(raw["key"].toString()))continue;events.append(QJsonObject{{"key",raw["key"].toString()},{"session",raw["session"].toString(QUuid::createUuid().toString())},{"at",raw["at"].toDouble()},{"ms",std::clamp(raw["ms"].toDouble(),0.,86400000.)},{"play",raw["play"].toBool()}});}clean["events"]=events;
  for(auto k:{"history","background","photo","translationDay","translationBytes","searches","lyricStyle","lyricSync"})if(data.contains(k))clean[k]=data[k];

  return clean;
}
void MusicCompanion::applyRestored(const QJsonObject &clean,const QString &text){m_data=clean;m_trackCache.clear();cancelLibraryPage();m_pendingMs=m_sessionMs=0;m_session=QUuid::createUuid().toString();m_playing=false;m_clock.restart();m_generation++;m_busy=false;m_lines.clear();m_source.clear();m_translation.reset();m_translationInfo.clear();m_lyricCache.clear();m_translationCache.clear();m_statisticsRevision=~quint64(0);m_statisticsReport={};m_insightsReport={};++m_statisticsGeneration;++m_storyRequest;m_stories->resetSummary();save();emit libraryChanged();emit lyricsChanged();emit message(text.isEmpty()?QStringLiteral("Backup restaurado. Arquivos locais precisam existir neste aparelho; reconecte suas contas se necessário."):text);}
bool MusicCompanion::restoreBackup(const QUrl &source){return restoreFullBackup(source);}
bool MusicCompanion::restoreFullBackup(const QUrl &source){
  if(!source.isLocalFile()||m_backup||m_syncing)return false;
  checkpoint();
  flush();
  m_saveTimer.stop();
  m_restoring=true;
  cancelLibraryPage();
  const auto sourcePath=source.toLocalFile(),path=m_path,mod=module();
  const auto written=m_written;
  const auto operation=m_backup=std::make_shared<BackupOperation>();
  m_backupTimer.start();
  emit backupChanged();
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,sourcePath,path,mod,written,operation]{
    QString error;
    QJsonObject clean;
    QFile file(sourcePath);
    if(!file.open(QIODevice::ReadOnly)){
      error=file.errorString();
    }else if(QJsonDocument::fromJson(file.peek(2048).split('\n').value(0)).object().value("version")==2){
      if(personal::readBackup(path,file,mod,error,[operation](qint64 bytes){
        operation->bytes=bytes;
        return !operation->canceled;
      }))clean=personal::load(path);
    }else if(file.size()>64*1024*1024){
      error=QStringLiteral("Backup JSON legado maior que 64 MiB");
    }else{
      auto validated=MusicCompanion::validateBackup(QJsonDocument::fromJson(file.readAll()).object(),mod,error);
      operation->bytes=file.pos();
      if(operation->canceled)error=QStringLiteral("Restauração cancelada");
      else if(!validated.isEmpty()){
        validated["libraryEpoch"]=QUuid::createUuid().toString();
        if(personal::save(path,validated,*written))clean=personal::load(path);
        else error=personal::writeError();
      }
    }
    if(!clean.isEmpty())*written=clean;
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,clean,error]{
      if(!self)return;
      self->m_restoring=false;
      self->m_backup.reset();
      self->m_backupTimer.stop();
      emit self->backupChanged();
      if(clean.isEmpty()){
        self->m_saveTimer.start();
        emit self->message(error.isEmpty()?QStringLiteral("Backup incompatível ou falha de gravação."):error);
      }else{
        self->applyRestored(clean);
        emit self->manualRestoreFinished();
      }
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
  return true;
}
bool MusicCompanion::syncSnapshot(SyncSnapshot done){
  if(m_backup||m_restoring||m_syncing)return false;
  checkpoint();
  m_syncing=true;
  const auto state=m_data;
  const auto path=m_path;
  const auto written=m_written;
  const auto mod=module();
  const auto revision=m_revision;
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,state,path,written,mod,revision,done]{
    QString error;
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    bool ok=personal::save(path,state,*written);
    if(!ok)error=personal::writeError();
    if(ok)ok=personal::writeBackup(path,buffer,mod,error);
    const auto data=ok?buffer.data():QByteArray();
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,ok,data,revision,error,done]{
      if(!self)return;
      self->m_syncing=false;
      done(ok,data,revision,error);
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
  return true;
}
bool MusicCompanion::syncRestore(const QByteArray &backup,quint64 revision,std::function<void(bool,const QString &)> done){
  if(m_backup||m_restoring||m_syncing)return false;
  if(revision!=m_revision||m_playing||m_pendingMs>0){
    done(false,QStringLiteral("A biblioteca mudou durante a sincronização"));
    return true;
  }
  flush();
  m_saveTimer.stop();
  m_restoring=true;
  m_syncing=true;
  cancelLibraryPage();
  const auto path=m_path,mod=module();
  const auto written=m_written;
  QPointer<MusicCompanion> self(this);
  QMetaObject::invokeMethod(m_disk,[self,backup,path,mod,written,done]{
    QString error;
    QJsonObject clean;
    QBuffer buffer;
    buffer.setData(backup);
    buffer.open(QIODevice::ReadOnly);
    if(personal::readBackup(path,buffer,mod,error))clean=personal::load(path);
    if(!clean.isEmpty())*written=clean;
    QMetaObject::invokeMethod(QCoreApplication::instance(),[self,clean,error,done]{
      if(!self)return;
      self->m_restoring=false;
      self->m_syncing=false;
      if(clean.isEmpty()){
        self->m_saveTimer.start();
        done(false,error.isEmpty()?QStringLiteral("Falha ao gravar a biblioteca sincronizada"):error);
        return;
      }
      self->applyRestored(clean,QStringLiteral("Biblioteca sincronizada com o Google Drive."));
      done(true,{});
    },Qt::QueuedConnection);
  },Qt::QueuedConnection);
  return true;
}
