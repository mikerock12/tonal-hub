#include "companion/MusicCompanion.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QThread>
#include <QElapsedTimer>
#include <QNetworkReply>
#include <QSslSocket>
#include <iostream>
#include <stdexcept>

#include "MuseTests.h"

class CompanionTests {
  static void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
  static void waitBackup(MusicCompanion &music){
    QElapsedTimer timer;
    timer.start();
    while(music.backupBusy()&&timer.elapsed()<10000){QCoreApplication::processEvents();QThread::msleep(2);}
    require(!music.backupBusy(),"backup operation timed out");
  }
public:
  static void run(){
    testMuse();
    QTemporaryDir dir;require(dir.isValid(),"temporary store unavailable");
    const QVariantMap song{{"provider","Internet Archive"},{"id","concert/01.mp3"},{"title","Synthetic Fire"},{"artist","Example"},{"genre","punk"},{"durationMs",2000},{"playable",true},{"stream","https://archive.org/download/concert/01.mp3"},{"password","never-store-this"}};
    {
      MusicCompanion m(nullptr,dir.path());m.selectTrack(song);
      m.favorite(song);require(m.favorites().size()==1,"favorite missing");
      auto playlist=m.createPlaylist("Tests");m.addToPlaylist(playlist,song);m.addToPlaylist(playlist,song);
      require(m.playlistTracks(playlist).size()==1,"playlist duplicates accepted");
      m.renamePlaylist(playlist,"Renamed");require(m.playlists()[0].toMap()["name"]=="Renamed","rename lost");
      QVariantMap signedTrack=song;signedTrack["stream"]="https://example.org/audio?token=private";
      require(!MusicCompanion::safeTrack(signedTrack).contains("stream"),"signed stream persisted");
      require(!MusicCompanion::safeTrack(song).contains("password"),"unknown sensitive field persisted");
      auto lrc=MusicCompanion::parseLyrics("[ar:Fixture]\n[offset:-100]\n[00:01.20][00:02.345]Synthetic line\n[00:00.50]Earlier line");
      // Padrão LRC: [offset:-100] atrasa a letra 100 ms (positivo adianta). Até a 0.23 o sinal era invertido.
      require(lrc.size()==3&&lrc[0].toMap()["time"].toInt()==600&&lrc[2].toMap()["time"].toInt()==2445,"LRC fractions, multiple stamps or offset broken");
      m.importLyrics("[00:00.00]fire rage fight\n[00:01.00]dance");
      require(m.retryLyrics(503,m.m_generation)&&m.retryLyrics(429,m.m_generation)&&!m.retryLyrics(503,m.m_generation)&&!m.retryLyrics(401,m.m_generation),"lyric retries not bounded to temporary failures");
      ++m.m_generation; // invalidate the queued retries before continuing with another version
      auto displayed=m.lines();displayed.insert(1,QVariantMap{{"time",500},{"text",""}});
      const int generation=m.m_generation;
      require(!m.useDisplayedLyrics("spotify:track:stale",displayed)&&m.m_generation==generation,"stale screen replaced current lyrics");
      auto screenSong=song;screenSong["uri"]="spotify:track:fixture";m.selectTrack(screenSong);
      require(m.useDisplayedLyrics("spotify:track:fixture",displayed)&&m.lines()==displayed,"displayed line times or blank verses changed");
      m.importLyrics("fogo\n\ndança",true);auto translatedLines=m.lines();
      require(m.useDisplayedLyrics("spotify:track:fixture",displayed)&&m.lines()==translatedLines,"reopening screen erased translation");
      auto other=displayed;auto changed=other[0].toMap();changed["text"]="Another version";other[0]=changed;
      const int oldGeneration=m.m_generation;m.m_busy=true;
      require(m.useDisplayedLyrics("spotify:track:fixture",other)&&!m.busy()&&m.m_generation>oldGeneration&&!m.lines()[0].toMap().contains("translation"),"changed lyric version kept stale translation or request");
      m.selectTrack(song);m.importLyrics("[00:00.00]fire rage fight\n[00:01.00]dance");
      require(m.current()["lyricsAnalyzed"].toBool(),"lyric evidence not analyzed");
      m.setFavorite(song,true);require(m.m_data["tracks"].toObject()[MusicCompanion::key(song)].toObject()["lyricsAnalyzed"].toBool(),"favorite erased lyric evidence");
      m.pulse(true,0);QThread::msleep(20);m.pulse(true,20);require(m.m_pendingMs>0&&m.m_pendingMs<=20,"actual progress not bounded by elapsed time");
      m.pulse(false,20);auto before=m.m_sessionMs;QThread::msleep(10);m.pulse(false,5000);require(m.m_sessionMs==before,"pause counted as listening");
      m.pulse(true,5000);QThread::msleep(10);m.pulse(true,30000);require(m.m_sessionMs==before,"seek jump counted as listening");
      auto events=QJsonArray();auto now=QDateTime::currentMSecsSinceEpoch();
      for(int i=0;i<3;i++)events.append(QJsonObject{{"session",QString::number(i)},{"key",MusicCompanion::key(song)},{"at",now-1000-i*60000},{"ms",60000},{"play",true}});
      events.append(QJsonObject{{"key",MusicCompanion::key(song)},{"at",now-20LL*86400000},{"ms",120000},{"play",true}});
      m.m_data["events"]=events;auto weekly=m.statistics(7,"artists"),monthly=m.statistics(30,"genres");
      require(weekly["plays"].toInt()==3&&weekly["ms"].toDouble()==180000&&monthly["ms"].toDouble()==300000,"period or duration totals incorrect");
      require(weekly["rows"].toList()[0].toMap()["tracks"].toList().size()==1,"chart drilldown duplicated tracks");
      require(weekly["vibe"].toString()=="Clima intenso"&&!weekly["recommendations"].toList().isEmpty(),"lexical evidence or genre recommendations missing");
      auto detail=weekly["rows"].toList()[0].toMap();require(detail["trackCount"].toInt()==1&&detail["plays"].toInt()==3&&detail["tracks"].toList()[0].toMap()["listenedMs"].toDouble()==180000,"detailed listening time or count missing");
      m.rememberSearch("  Nirvana  ");m.rememberSearch("L7");m.rememberSearch("nirvana");require(m.searches().size()==2&&m.searches()[0]=="nirvana","search history deduplication failed");m.forgetSearch("L7");require(m.searches().size()==1,"search history removal failed");
      m.setLyricStyle("lyricFont","Mono");m.setLyricStyle("translationColor","#FFBBD9");m.setLyricStyle("lyricSize",999);m.setLyricStyle("translationFont","invalid");require(m.lyricStyle()["lyricFont"]=="Mono"&&m.lyricStyle()["lyricSize"].toInt()==44&&m.lyricStyle()["translationFont"]=="Sans","lyric preferences validation failed");
      require(m.insights(7)["modelCoverage"].toInt()==1,"trained topic coverage missing");
      m.addToPlaylist(playlist,song);require(m.m_data["tracks"].toObject()[MusicCompanion::key(song)].toObject()["topics"].toObject().size()==8,"playlist erased trained analysis");
      m.mergeMetadata(MusicCompanion::key(song),{{"album","Fixture Album"},{"image","https://example.org/cover.jpg"},{"genreSource","Fixture source"}});m.selectTrack(song);require(m.current()["album"]=="Fixture Album"&&m.current()["image"]=="https://example.org/cover.jpg","sparse track erased album/artwork metadata");
      m.importLyrics("[00:10.00]First\n[00:20.00]Second\n[00:30.00]Last");m.alignLyrics(1,15000);require(m.syncOffset()==5000&&m.lineAt(15000)==1&&m.lineAt(25000)==2,"manual alignment incorrect");require(m.lines()[1].toMap()["time"].toInt()==20000,"alignment mutated source timestamp");m.setSyncEnabled(false);require(m.lineAt(99000)==-1,"sync disable ignored");m.setSyncEnabled(true);require(m.lineAt(25000)==2,"sync toggle lost offset");require(m.exportSyncFeedback(QUrl::fromLocalFile(dir.path()+"/sync.json")),"feedback export failed");QFile syncFile(dir.path()+"/sync.json");syncFile.open(QIODevice::ReadOnly);auto feedback=syncFile.readAll();require(feedback.contains("offsetMs")&&!feedback.contains("Second"),"feedback lacks offset or includes lyric text");
      m.setLyricStyle("lyricEffect","Neon");m.setLyricStyle("translationItalic",true);m.setLyricStyle("lyricOutlineColor","#00C9FF");require(m.lyricStyle()["lyricEffect"]=="Neon"&&m.lyricStyle()["translationItalic"].toBool(),"effect preferences failed");m.setLyricStyle("lyricEffect","invalid");require(m.lyricStyle()["lyricEffect"]=="Neon","invalid effect accepted");
      require(MusicCompanion::lyricFonts().size()>=10&&MusicCompanion::lyricEffects().size()>=10,"at least 10 fonts and 10 effects");
      for(const auto &font:MusicCompanion::lyricFonts()){m.setLyricStyle("translationFont",font);require(m.lyricStyle()["translationFont"]==font,"lyric font option rejected");}
      for(const auto &effect:MusicCompanion::lyricEffects()){m.setLyricStyle("translationEffect",effect);require(m.lyricStyle()["translationEffect"]==effect,"lyric effect option rejected");}
      m.setLyricStyle("translationFont","Sans");m.setLyricStyle("translationEffect","Normal");
      m.importLyrics("Hello\nworld");m.importLyrics("Olá\nmundo",true);require(!m.busy()&&m.lines()[1].toMap()["translation"]=="mundo"&&m.translationInfo()["kind"]=="local_user","imported translation not aligned");
      {const auto before=m.lines();m.translate("auto");require(!m.busy()&&m.lines()==before,"ready translation requested again on mode change");}
      {const QString mode=m.lyricViewMode();m.setLyricViewMode("translation_only");require(m.lyricViewMode()=="translation_only"&&m.lines()[1].toMap()["only"]=="mundo","view mode or translation-only text missing");m.setLyricViewMode("invalid");require(m.lyricViewMode()=="translation_only","invalid view mode accepted");m.setLyricViewMode(mode.isEmpty()?"original":mode);}
      m.importLyrics("Eu não sei o que fazer\nVocê é meu coração\nNão vou embora agora");m.translateWith("");
      {QElapsedTimer wait;wait.start();while(m.busy()&&wait.elapsed()<2000){QCoreApplication::processEvents();QThread::msleep(5);}}
      require(!m.busy()&&m.translationInfo()["status"]=="not_needed","Portuguese lyrics sent to translation");
      require(m.statistics(7,"albums")["rows"].toList().size()==1,"known album missing from ranking");m.mergeMetadata(MusicCompanion::key(song),{{"genre","punk"}});m.save();auto summary=m.summary("track",MusicCompanion::key(song));require(summary["plays"].toInt()==4&&summary["ms"].toDouble()==300000,"inline summary differs from full journal");
      m.m_pendingMs=0;m.flush();
    }
    QFile file(dir.path()+"/music-library.sqlite");require(file.open(QIODevice::ReadOnly),"SQLite database missing");auto bytes=file.readAll();require(!bytes.contains("never-store-this")&&!bytes.contains("token=private")&&!bytes.contains("fire rage fight"),"private payload or lyric text leaked to library");
    MusicCompanion restored(nullptr,dir.path());require(restored.favorites().size()==1&&restored.playlists().size()==1,"library did not survive restart");
    require(restored.searches().size()==1&&restored.lyricStyle()["translationColor"]=="#FFBBD9","search or style did not persist");
    auto backup=QUrl::fromLocalFile(dir.path()+"/portable.tonal-backup.json");require(restored.exportBackup(backup),"backup export failed");waitBackup(restored);
    restored.deletePlaylist(restored.playlists()[0].toMap()["id"].toString());require(restored.restoreBackup(backup),"backup restore failed");waitBackup(restored);require(restored.playlists().size()==1,"restored playlist missing");
    require(restored.lyricStyle()["lyricFont"]=="Mono"&&restored.searches().size()==1,"preferences absent from restored backup");
    auto facts=MusicCompanion::artistFacts(QJsonObject{{"id","12345678-1234-1234-1234-123456789012"},{"type","Group"},{"begin-area",QJsonObject{{"name","Cidade de teste"}}},{"life-span",QJsonObject{{"begin","1994"}}}});
    require(facts["facts"].toList().contains("Início: 1994 · em atividade")&&facts["facts"].toList().contains("Origem: Cidade de teste"),"artist facts lost sourced fields");
    {   // 0.18.1: members merged by MBID, roles translated, current first; ages only from registered dates.
        QJsonArray rels;
        auto rel=[](const char *id,const char *name,QJsonArray attrs,const char *begin,const QJsonValue &end,bool ended){return QJsonObject{{"type","member of band"},{"direction","backward"},{"ended",ended},{"begin",begin},{"end",end},{"attributes",attrs},{"artist",QJsonObject{{"id",id},{"name",name}}}};};
        rels.append(rel("aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa","Ex Baterista",QJsonArray{"drums (drum set)"},"1988",QJsonValue("1990"),true));
        rels.append(rel("bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb","Vocalista",QJsonArray{"lead vocals","original"},"1987",QJsonValue(),false));
        rels.append(rel("bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb","Vocalista",QJsonArray{"guitar","original"},"1987",QJsonValue(),false));
        rels.append(QJsonObject{{"type","member of band"},{"direction","forward"},{"artist",QJsonObject{{"id","cccccccc-cccc-cccc-cccc-cccccccccccc"},{"name","Outra banda"}}}});
        auto band=MusicCompanion::artistFacts(QJsonObject{{"type","Group"},{"relations",rels},{"life-span",QJsonObject{{"begin","1987"},{"end","1994-04-05"},{"ended",true}}}});
        auto members=band["members"].toList();
        require(members.size()==2&&members[0].toMap()["name"]=="Vocalista"&&members[0].toMap()["roles"].toStringList()==QStringList({"vocal","guitarra"}),"members not merged/ordered");
        require(band["facts"].toList().contains("Início: 1987 · encerrada em 1994"),"band period lost");
        const QDate today(2026,11,26);
        auto singer=members[0].toMap();singer["born"]="1967-02-20";
        require(!singer["current"].toBool()&&singer["memberStatus"]=="last_known","ended band member is never current");
        require(MusicCompanion::memberLine(singer,today)=="Vocalista — vocal, guitarra · 1987–fim (última formação) · 59 anos","ended band last-known member line");
        auto activeBand=MusicCompanion::artistFacts(QJsonObject{{"type","Group"},{"relations",rels},{"life-span",QJsonObject{{"begin","1987"},{"ended",false}}}});
        auto activeSinger=activeBand["members"].toList()[0].toMap();activeSinger["born"]="1967-02-20";
        require(MusicCompanion::memberLine(activeSinger,today)=="Vocalista — vocal, guitarra · desde 1987 · 59 anos","active band current member line");
        auto drummer=members[1].toMap();drummer["born"]="1967";drummer["died"]="1994-04-05";
        require(MusicCompanion::memberLine(drummer,today)=="Ex Baterista — bateria · 1988–1990 · 1967–1994 (aos cerca de 27 anos)","former member line");
        require(MusicCompanion::memberAge("","",today).isEmpty()&&MusicCompanion::memberAge("2030-01-01","",today).isEmpty(),"unknown age invented");
        QJsonArray links;links.append(QJsonObject{{"target-type","artist"},{"artist",QJsonObject{{"id","5b11f4ce-a62d-471e-81fc-a69a8278c7da"}}}});
        require(MusicCompanion::linkedArtist(QJsonObject{{"relations",links}})=="5b11f4ce-a62d-471e-81fc-a69a8278c7da","spotify link identity");
        links.append(QJsonObject{{"target-type","artist"},{"artist",QJsonObject{{"id","11111111-1111-1111-1111-111111111111"}}}});
        require(MusicCompanion::linkedArtist(QJsonObject{{"relations",links}}).isEmpty(),"ambiguous spotify link accepted");
    }
    require(!MusicCompanion::artistFacts({}).value("facts").toList().size()&&MusicCompanion::artistFacts({})["url"].toString().isEmpty(),"missing artist fields fabricated facts or source");
    auto args=QCoreApplication::arguments();int exportAt=args.indexOf("--export");if(exportAt>=0){require(restored.exportBackup(QUrl::fromLocalFile(args.value(exportAt+1))),"interop export failed");waitBackup(restored);}
    int importAt=args.indexOf("--import");if(importAt>=0){require(restored.restoreBackup(QUrl::fromLocalFile(args.value(importAt+1))),"Android backup import failed");waitBackup(restored);require(!restored.favorites().isEmpty(),"Android favorite missing");}
    restored.clearHistory();require(restored.statistics(7,"artists")["plays"].toInt()==0&&restored.favorites().size()==1,"clear history removed library or kept counts");
    if(args.contains("--live-translation")){
      QObject::connect(&restored.m_net,&QNetworkAccessManager::finished,&restored,[](QNetworkReply *r){std::cerr<<"Synthetic translation HTTP="<<r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()<<" error="<<int(r->error())<<" bytes="<<r->bytesAvailable()<<" ssl="<<QSslSocket::supportsSsl()<<"\n";});
      restored.selectTrack(song);restored.importLyrics("[00:00.00]Hello world");restored.translate("auto");QElapsedTimer deadline;deadline.start();
      while(restored.busy()&&deadline.elapsed()<30000){QCoreApplication::processEvents();QThread::msleep(20);}
      auto translated=restored.lines().value(0).toMap()["translation"].toString();if(!translated.contains("Olá",Qt::CaseInsensitive))std::cerr<<"Translation status: "<<restored.lyricStatus().toStdString()<<"\n";require(translated.contains("Olá",Qt::CaseInsensitive),"live pt-BR translation failed");std::cout<<"LIVE_TRANSLATION_PASS: synthetic phrase translated to Portuguese\n";
    }
    if(args.contains("--live-lyrics")){
      // 0.25.0: busca e tradução reais (fontes gratuitas sem chave; MyMemory e depois Google). A saída tem só
      // metadados (fonte, status, contagens, idioma); nenhum verso de letra ou de tradução é impresso.
      // Organização própria dos testes ao vivo: o saldo diário do MyMemory fica separado do app real.
      QCoreApplication::setOrganizationName(QStringLiteral("TonalLiveTests"));
      const int at=int(args.indexOf("--live-lyrics"));QFile in(args.value(at+1));require(in.open(QIODevice::ReadOnly),"live lyrics track list missing");
      const QJsonArray tracks=QJsonDocument::fromJson(in.readAll()).array();QJsonArray report;
      MusicCompanion live(nullptr,dir.path()+"/live-lyrics");live.setLyricViewMode("bilingual");
      for(const auto &v:tracks){const QJsonObject t=v.toObject();
        live.selectTrack({{"provider","Fixture"},{"id",t["artist"].toString()+"|"+t["title"].toString()+"|"+QString::number(t["durationMs"].toInt())},{"title",t["title"].toString()},{"artist",t["artist"].toString()},{"album",t["album"].toString()},{"durationMs",t["durationMs"].toInt()}});
        QElapsedTimer clock;clock.start();live.fetchLyrics();while(live.busy()&&clock.elapsed()<90000){QCoreApplication::processEvents();QThread::msleep(20);}
        const qint64 lookupMs=clock.elapsed();QJsonObject row{{"group",t["group"]},{"artist",t["artist"]},{"title",t["title"]},{"durationMs",t["durationMs"]},{"lookupMs",double(lookupMs)}};
        const auto lines=live.lines();int nonEmpty=0;bool synced=false;for(const auto &l:lines){const auto m=l.toMap();if(!m["text"].toString().isEmpty())nonEmpty++;synced=synced||m["time"].toInt()>=0;}
        row["found"]=!lines.isEmpty();row["lines"]=int(lines.size());row["verses"]=nonEmpty;row["synced"]=synced;row["source"]=live.lyricSource();row["providerId"]=live.m_lyricProviderId;row["matchedBy"]=live.m_lyricSourceInfo.value("matchedBy").toString();row["sourceUrl"]=live.m_lyricSourceInfo.value("sourceUrl").toString();row["lookupAttempts"]=QJsonArray::fromStringList(live.m_lyricSourceInfo.value("attempts").toStringList());row["lookupStatus"]=live.m_lyricSourceInfo.value("status").toString();
        row["status"]=live.lyricStatus().contains("instrumental",Qt::CaseInsensitive)?"instrumental":lines.isEmpty()?"not_found_or_unavailable":"found";
        if(lines.isEmpty())row["statusText"]=live.lyricStatus();
        if(!lines.isEmpty()&&t["translate"].toBool(true)){
          clock.restart();live.translate("auto");while(live.busy()&&clock.elapsed()<150000){QCoreApplication::processEvents();QThread::msleep(20);}
          const auto info=live.translationInfo();int translated=0,gaps=0;for(const auto &l:live.lines()){const auto m=l.toMap();if(m["text"].toString().isEmpty())continue;if(m["gap"].toBool())gaps++;else if(!m["translation"].toString().isEmpty()||m["continuation"].toBool())translated++;}
          row["translation"]=QJsonObject{{"status",info["status"].toString()},{"kind",info["kind"].toString()},{"provider",info["providerLabel"].toString()},{"sourceLanguage",info["sourceLanguage"].toString()},{"completeness",info["completeness"].toDouble()},{"translatedVerses",translated},{"gaps",gaps},{"ms",double(clock.elapsed())},{"notice",info["notice"].toString()},{"attempts",QJsonArray::fromStringList(info["attempts"].toStringList())}};
        }
        report.append(row);std::cout<<"LIVE_LYRICS "<<QJsonDocument(row).toJson(QJsonDocument::Compact).toStdString()<<"\n"<<std::flush;
        QElapsedTimer pause;pause.start();while(pause.elapsed()<1200){QCoreApplication::processEvents();QThread::msleep(20);} // ritmo gentil com o LRCLIB
      }
      if(args.size()>at+2){QFile out(args.value(at+2));if(out.open(QIODevice::WriteOnly))out.write(QJsonDocument(report).toJson());}
    }
    if(args.contains("--live-artist")){
      MusicCompanion notes(nullptr,dir.path()+"/artist-notes");
      for(const auto &band:QList<QPair<QString,QString>>{{"Veruca Salt","American Thighs"},{"Nirvana","In Utero"}}){
        notes.selectTrack({{"provider","Fixture"},{"id",band.first},{"title","Metadata check"},{"artist",band.first},{"album",band.second}});notes.loadArtistNotes();QElapsedTimer timeout;timeout.start();
        while((notes.artistNotes().isEmpty()||notes.artistNotes().value("busy").toBool())&&timeout.elapsed()<90000){QCoreApplication::processEvents();QThread::msleep(20);}
        auto result=notes.artistNotes();std::cout<<"LIVE_ARTIST "<<band.first.toStdString()<<" "<<QJsonDocument(QJsonObject::fromVariantMap(result)).toJson(QJsonDocument::Compact).toStdString()<<"\n";
        require(!result.value("url").toString().isEmpty()&&!result.value("facts").toList().isEmpty(),"live artist lookup did not return sourced facts");
      }
    }
    std::cout<<"COMPANION_PASS: persistence, deduplication, privacy, actual progress, pause, seek, periods, evidence, chart drilldown, LRC\n";
  }
};
int main(int argc,char **argv){QCoreApplication app(argc,argv);try{CompanionTests::run();return 0;}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
