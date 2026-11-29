#include "companion/MusicCompanion.h"
#include "companion/PersonalDatabase.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition,const char *message){
  if(!condition)throw std::runtime_error(message);
}
QVariantMap track(int index){
  const auto uri="spotify:track:"+QString::number(index).rightJustified(22,'0');
  return {{"id",uri},{"uri",uri},{"provider","Spotify"},
          {"title","Fixture "+QString::number(index)},{"artist","Ohio sintético"},
          {"album",QString(400,QChar(u'é'))},{"playable",true}};
}
QString keyAt(int index){return MusicCompanion::key(track(index));}
void sql(const QString &path,const QStringList &statements){
  {
    auto db=QSqlDatabase::addDatabase("QSQLITE","v4-fixture");
    db.setDatabaseName(path);
    require(db.open(),"open fixture SQL");
    for(const auto &statement:statements){
      QSqlQuery query(db);
      require(query.exec(statement),"fixture SQL");
    }
  }
  QSqlDatabase::removeDatabase("v4-fixture");
}
void seed(const QString &path,int size){
  QJsonObject previous;
  for(int base=0;base<size;base+=1000){
    QJsonObject tracks;
    for(int i=base;i<std::min(size,base+1000);++i)tracks[keyAt(i)]=QJsonObject::fromVariantMap(track(i));
    require(personal::save(path,{{"tracks",tracks}},previous),"seed tracks");
  }
}
bool persist(MusicCompanion &music){
  bool done=false,ok=false;
  music.persist([&](bool value){ok=value;done=true;});
  QElapsedTimer timer;
  timer.start();
  while(!done&&timer.elapsed()<10000){
    QCoreApplication::processEvents();
    QThread::msleep(2);
  }
  require(done,"persistence completion timed out");
  return ok;
}
QString fileIn(const QTemporaryDir &folder){return folder.filePath("music-library.sqlite");}
void importThreshold(int size){
  QTemporaryDir folder;
  const auto path=fileIn(folder);
  seed(path,size);
  {
    MusicCompanion music(nullptr,folder.path());
    QVariantList tracks;
    for(int i=size;i<size+200;++i)tracks.append(track(i));
    const auto playlist=music.importPlaylist("Ohio sintético",{}, {},tracks,{},"draft-threshold");
    require(!playlist.isEmpty()&&persist(music),"200-track Text playlist above previous limit");
    require(music.importPlaylist("Retry",{}, {},tracks,{},"draft-threshold")==playlist&&music.playlists().size()==1,
            "same draft id became a duplicate playlist");
  }
  MusicCompanion reopened(nullptr,folder.path());
  require(personal::trackCount(path)==size+200,"track count after reopen");
  require(reopened.playlistTracks("draft-threshold").size()==200,"playlist after reopen");
  require(!reopened.storedTrack(keyAt(0)).isEmpty(),"oldest unprotected metadata lost");
}
void recoveryAndMigration(){
  QTemporaryDir folder;
  auto path=fileIn(folder);
  QJsonObject previous;
  QJsonArray entries{keyAt(1),keyAt(1),keyAt(0)};
  QJsonObject state{{"tracks",QJsonObject{{keyAt(1),QJsonObject::fromVariantMap(track(1))},
                                          {keyAt(0),QJsonObject::fromVariantMap(track(0))}}},
                    {"favorites",QJsonArray{keyAt(1)}},
                    {"events",QJsonArray{QJsonObject{{"session","first-listen"},{"key",keyAt(1)},
                                                     {"at",1},{"ms",2000},{"play",false}}}},
                    {"playlists",QJsonArray{QJsonObject{{"id","legacy-list"},{"name","Legacy"},{"tracks",entries}}}}};
  require(personal::save(path,state,previous),"seed migration");
  sql(path,{"DROP INDEX playlist_items_track","DROP INDEX favorites_position","DROP INDEX tracks_search_fields","PRAGMA user_version=1"});
  MusicCompanion music(nullptr,folder.path());
  require(persist(music),"transactional schema 1 migration");
  require(music.playlistTracks("legacy-list").size()==3&&music.favorites().size()==1,"upgrade lost playlist entries or favorite");
  require(personal::fullSnapshot(path)["events"].toArray().size()==1,"upgrade lost history");
  sql(path,{"CREATE TRIGGER force_import_failure BEFORE INSERT ON playlist_items WHEN NEW.position=2 "
            "BEGIN SELECT RAISE(ABORT, 'fixture disk write rejected'); END"});
  const auto id=music.importPlaylist("Interrupted",{}, {},{track(2),track(3),track(4)});
  require(!id.isEmpty()&&!persist(music),"failure injection missed");
  require(personal::trackCount(path)==2&&personal::playlistById(path,id).isEmpty(),
          "tracks or playlist committed after failed transaction");
  music.deletePlaylist(id);
  sql(path,{"DROP TRIGGER force_import_failure"});
  const auto retry=music.importPlaylist("Retry",{}, {},{track(2),track(3),track(4)});
  require(persist(music)&&music.playlistTracks(retry).size()==3,"retry after rollback");
  for(int i=0;i<10;++i){
    const auto id=music.importPlaylist("Shared track",{}, {},{track(1)});
    require(!id.isEmpty(),"repeated identity import");
  }
  require(persist(music)&&personal::trackCount(path)==5,"duplicate identities across ten playlists");
  require(music.playlists().size()==12,"playlist occurrences across ten playlists");
}
}

int main(int argc,char **argv){
  QCoreApplication app(argc,argv);
  try{
    const auto args=app.arguments();
    const int inputIndex=args.indexOf("--import");
    if(inputIndex>=0){
      QTemporaryDir imported;
      QFile input(args.value(inputIndex+1));
      require(input.open(QIODevice::ReadOnly),"open Android backup fixture");
      QString error;
      const auto path=fileIn(imported);
      require(personal::readBackup(path,input,"tonalify",error),"Android to Qt streaming backup");
      require(personal::trackCount(path)==100000,"Android to Qt import count");
      require(personal::playlistKeys(path,"legacy-0",0,501).size()==500,"Android to Qt occurrences");
      std::cout<<"ANDROID_TO_WINDOWS_BACKUP_PASS\n";
      return 0;
    }
    for(int count:{2999,3000,3001,10000,50000})importThreshold(count);
    recoveryAndMigration();
    QTemporaryDir folder,restored;
    const auto path=fileIn(folder),restoredPath=fileIn(restored);
    QElapsedTimer timer;
    QJsonArray timings;
    int seeded=0;
    QJsonObject previous;
    for(int count:{3000,10000,30000,100000}){
      timer.start();
      for(int base=seeded;base<count;base+=1000){
        QJsonObject tracks;
        for(int i=base;i<std::min(count,base+1000);++i)tracks[keyAt(i)]=QJsonObject::fromVariantMap(track(i));
        require(personal::save(path,{{"tracks",tracks}},previous),"benchmark insert");
      }
      const auto writeMs=timer.elapsed();
      seeded=count;
      timer.restart();
      require(!personal::load(path).contains("tracks"),"startup loaded catalog metadata");
      const auto openMs=timer.nsecsElapsed()/1000;
      timer.restart();
      const auto page=personal::trackPage(path,"","",101);
      require(page.size()==101,"first page");
      const auto pageUs=timer.nsecsElapsed()/1000;
      timer.restart();
      const auto match=personal::trackPage(path,"","Fixture 0",101);
      require(match.size()==1,"old track outside prior window");
      const auto searchUs=timer.nsecsElapsed()/1000;
      QString cursor;
      timer.restart();
      for(int i=0;i<20;++i){
        const auto items=personal::trackPage(path,cursor,"",101);
        require(items.size()==101,"20 consecutive pages");
        cursor=items[99].toObject()["key"].toString();
      }
      timings.append(QJsonObject{{"tracks",count},{"write_batch_ms",writeMs},{"open_us",openMs},
                                 {"page_us",pageUs},{"search_us",searchUs},{"twenty_pages_ms",timer.elapsed()}});
    }
    QJsonArray lists;
    for(int i=0;i<50;++i){
      QJsonArray entries;
      for(int j=0;j<500;++j)entries.append(keyAt((i*500+j)%10000));
      lists.append(QJsonObject{{"id","windows-"+QString::number(i)},{"name","Fixture"},{"tracks",entries},
                               {"cover","data:image/jpeg;base64,"+QString(160000,QChar('A'))}});
    }
    QJsonArray favorites;
    for(int i=0;i<3100;++i)favorites.append(keyAt(i));
    require(personal::save(path,{{"playlists",lists},{"favorites",favorites}},previous),"large collection fixture");
    require(personal::playlistKeys(path,"windows-49",499,2).size()==1,"last page occurrence");
    const int outputIndex=args.indexOf("--export");
    const auto outputPath=outputIndex>=0?args.value(outputIndex+1):folder.filePath("full.tonal-backup");
    QFile archive(outputPath);
    require(archive.open(QIODevice::WriteOnly),"open large archive");
    QString error;
    timer.restart();
    require(personal::writeBackup(path,archive,"tonalify",error),"export 100k archive");
    const auto exportMs=timer.elapsed();
    const auto archiveBytes=archive.size();
    require(archiveBytes>7*1024*1024,"archive did not cross historic limit");
    archive.close();
    require(archive.open(QIODevice::ReadOnly),"reopen archive");
    timer.restart();
    require(personal::readBackup(restoredPath,archive,"tonalify",error),"restore 100k archive");
    const auto restoreMs=timer.elapsed();
    require(personal::trackCount(restoredPath)==100000&&personal::load(restoredPath)["favorites"].toArray().size()==3100,
            "large archive truncated");
    require(personal::playlistById(restoredPath,"windows-49")["cover"].toString().size()>160000,"cover lost");
    require(archive.seek(0),"rewind large archive");
    require(!personal::readBackup(restoredPath,archive,"indie",error),"cross-player restore accepted");
    require(archive.seek(0),"rewind for cancellation");
    require(!personal::readBackup(restoredPath,archive,"tonalify",error,[](qint64 bytes){return bytes<100000;}),
            "cancelled restore committed");
    require(personal::trackCount(restoredPath)==100000,"cancelled restore touched live data");
    archive.close();
    QFile damaged(folder.filePath("damaged.tonal-backup"));
    require(damaged.open(QIODevice::WriteOnly)&&archive.open(QIODevice::ReadOnly),"open corruption fixture");
    damaged.write(archive.read(100000));damaged.close();archive.close();
    require(damaged.open(QIODevice::ReadOnly)&&!personal::readBackup(restoredPath,damaged,"tonalify",error),"truncated restore accepted");
    require(personal::trackCount(restoredPath)==100000,"corrupt restore touched live data");
    QJsonObject metrics{{"seeded_windows",timings},{"archive_bytes",archiveBytes},{"export_ms",exportMs},{"restore_ms",restoreMs}};
    std::cout<<"LIBRARY_V4_PASS "<<QJsonDocument(metrics).toJson(QJsonDocument::Compact).constData()<<'\n';
    return 0;
  }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
