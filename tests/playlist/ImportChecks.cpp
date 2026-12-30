#include "CoreCases.hpp"
#include "playlist/TextPlaylistImport.hpp"
#include "playlist/PlaylistFiles.h"
#include "companion/MusicCompanion.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QImage>
#include <QFile>
#include <QCryptographicHash>
#include <QDir>
#include <QRegularExpression>
#include <iostream>

void waitFor(const std::function<bool()> &predicate,const char *message="asynchronous import timed out",int timeout=5000){
    QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<timeout){QCoreApplication::processEvents();QThread::msleep(2);}expectCore(predicate(),message);
}
QJsonObject spotifyTrack(){return {{"uri","spotify:track:1234567890123456789012"},{"name","Seether"},{"artists",QJsonArray{QJsonObject{{"name","Veruca Salt"},{"id","VVVVVVVVVVVVVVVVVVVVV1"}}}},{"album",QJsonObject{{"name","American Thighs"}}}};}
int main(int argc,char **argv){QCoreApplication app(argc,argv);app.setOrganizationName("TonalTests");app.setApplicationName("TextPlaylist");
    try{
        playlistCoreCases();QTemporaryDir storage;QString saved;
        {
        MusicCompanion music(nullptr,storage.path());int writes=0,creates=0,puts=0,covers=0,remoteCount=0,visibilityPuts=0;bool dropCreate=false,dropBatch=false,dropCover=true,remotePublic=false;
        TextPlaylistImport importer(&music,[&](const QByteArray &method,const QString &path,const QVariantMap &query,const QByteArray &body,const QByteArray &mime,TextPlaylistImport::Reply cb,std::function<bool()> alive){
            expectCore(alive(),"request generation guard");int status=200;QJsonDocument result;
            if(method=="GET"&&path=="/search"){
                expectCore(query.value("limit").toInt()==10,"development-mode search limit");
                if(query.value("type")=="artist")result=QJsonDocument(QJsonObject{{"artists",QJsonObject{{"items",QJsonArray{QJsonObject{{"id","VVVVVVVVVVVVVVVVVVVVV1"},{"name","Veruca Salt"}}}}}}});
                else {expectCore(query.value("market")=="from_token","track search uses the account market");result=QJsonDocument(QJsonObject{{"tracks",QJsonObject{{"items",QJsonArray{spotifyTrack()}}}}});}
            }else if(method=="POST"&&path=="/me/playlists"){
                ++creates;++writes;expectCore(QJsonDocument::fromJson(body).object()["public"]==false,"private publication explicit");status=dropCreate?503:201;result=QJsonDocument(QJsonObject{{"id","abcdefghijklmnopqrstuv"}});
                remotePublic=true; // simula o Spotify ignorando "public": false na criação
            }else if(method=="GET"&&path=="/playlists/abcdefghijklmnopqrstuv"){
                expectCore(query.value("fields")=="public","visibility check reads only the public field");result=QJsonDocument(QJsonObject{{"public",remotePublic}});
            }else if(method=="PUT"&&path=="/playlists/abcdefghijklmnopqrstuv"){
                ++writes;++visibilityPuts;const auto o=QJsonDocument::fromJson(body).object();expectCore(o.size()==1&&o["public"]==false,"visibility correction sends only public:false");remotePublic=o["public"].toBool();
            }else if(method=="GET"&&path.contains("/items")){
                QJsonArray items;for(int i=0;i<remoteCount;++i)items.append(QJsonObject{{"item",spotifyTrack()}});result=QJsonDocument(QJsonObject{{"items",items}});
            }else if(path.endsWith("/items")){
                ++writes;auto items=QJsonDocument::fromJson(body).object()["uris"].toArray();expectCore(items.size()<=100,"Spotify batch bound");remoteCount=method=="PUT"?int(items.size()):remoteCount+int(items.size());if(method=="PUT")++puts;status=dropBatch?503:201;
            }else if(path.endsWith("/images")){
                ++writes;++covers;expectCore(mime=="image/jpeg"&&body.startsWith("/9j/")&&body.size()<=256*1024,"base64 JPEG cover contract");status=dropCover?403:202;
            }
            QTimer::singleShot(0,&app,[=]{cb(status,result);});
        });
        importer.parse("Veruca Salt - Seether\nVeruca Salt - Seether");expectCore(writes==0,"parse writes to account");importer.search();waitFor([&]{return !importer.busy();});expectCore(importer.selectedCount()==2&&writes==0,"review has no remote side effects");
        QImage image(64,64,QImage::Format_RGB32);image.fill(Qt::blue);auto coverPath=storage.filePath("cover.png");expectCore(image.save(coverPath),"test cover fixture");expectCore(importer.setCover(QUrl::fromLocalFile(coverPath)),"bounded native cover conversion");
        expectCore(importer.saveLocal("Teste local","Descrição",false),"local atomic save");waitFor([&]{return !importer.busy();});saved=importer.savedId();expectCore(music.playlistTracks(saved).size()==2&&writes==0,"local preserves reprise without Spotify write");
        {const auto audit=music.playlistDetails(saved)["importAudit"].toList();expectCore(audit.size()==2&&audit[0].toMap()["match"]=="EXACT_MATCH"&&audit[0].toMap()["requested"]=="Veruca Salt - Seether","import audit keeps requested reference and decision");}
        importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(creates==1&&puts==1&&remoteCount==2,"cloud create/items");
        expectCore(visibilityPuts==1&&!remotePublic&&!music.playlistDetails(saved)["spotifyPublic"].toBool(),"create that ignored public:false is corrected once and confirmed");
        expectCore(importer.status().contains("fora do seu perfil")&&importer.status().contains("Tornar privada"),"final status explains profile vs. app privacy");
        expectCore(covers==1&&!music.playlistDetails(saved)["coverSynced"].toBool(),"cover failure should preserve successful tracks");dropCover=false;
        importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(creates==1&&puts==1&&covers==2&&music.playlistDetails(saved)["coverSynced"].toBool(),"cover retry duplicated tracks/playlist");
        expectCore(visibilityPuts==1,"confirmed visibility is re-read without another correction");
        QVariantList many;for(int i=0;i<201;++i)many<<music.playlistTracks(saved).first();auto bulk=music.importPlaylist("201 faixas","",QString(),many);expectCore(importer.loadSaved(bulk),"resume local bulk playlist");importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(creates==2&&remoteCount==201,"multi-batch sync preserves all 201 tracks");
        importer.parse("Veruca Salt - Seether");importer.search();waitFor([&]{return !importer.busy();});expectCore(importer.saveLocal("Resposta perdida","",false),"second local save");waitFor([&]{return !importer.busy();});dropCreate=true;importer.sync(false);waitFor([&]{return !importer.busy();});int previous=creates;importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(creates==previous,"uncertain POST repeated creation");
        importer.acknowledgeUncertainCreate();dropCreate=false;dropBatch=true;importer.sync(false);waitFor([&]{return !importer.busy();});previous=puts;dropBatch=false;importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(puts==previous&&remoteCount==1,"uncertain items must be verified, not blindly repeated");
        importer.parse("Veruca Salt - Seether");importer.search();importer.cancel();importer.parse("L7 - Shove");QCoreApplication::processEvents();expectCore(importer.rows().first().toMap()["title"]=="Shove"&&importer.selectedCount()==0,"stale search corrupted a new draft");
        }
        {
            MusicCompanion music(nullptr,storage.path());QVariantList remote;remote<<QVariantMap{{"uri","spotify:track:AAAAAAAAAAAAAAAAAAAAAA"}}<<QVariantMap{{"uri","spotify:track:BBBBBBBBBBBBBBBBBBBBBB"}};int posts=0,puts=0,creates=0;bool drop=true;
            TextPlaylistImport importer(&music,[&](const QByteArray &method,const QString &path,const QVariantMap &query,const QByteArray &body,const QByteArray &,TextPlaylistImport::Reply cb,std::function<bool()> alive){
                expectCore(alive(),"append request generation");int status=200;QJsonDocument result;
                if(method=="GET"&&path=="/search")result=query.value("type")=="artist"
                    ?QJsonDocument(QJsonObject{{"artists",QJsonObject{{"items",QJsonArray{QJsonObject{{"id","VVVVVVVVVVVVVVVVVVVVV1"},{"name","Veruca Salt"}}}}}}})
                    :QJsonDocument(QJsonObject{{"tracks",QJsonObject{{"items",QJsonArray{spotifyTrack()}}}}});
                else if(method=="GET"&&path.contains("/items")){QJsonArray items;for(const auto &track:remote)items.append(QJsonObject{{"item",QJsonObject::fromVariantMap(track.toMap())}});result=QJsonDocument(QJsonObject{{"items",items}});}
                else if(method=="POST"&&path.endsWith("/items")){++posts;for(auto uri:QJsonDocument::fromJson(body).object()["uris"].toArray())remote<<QVariantMap{{"uri",uri.toString()}};status=drop?503:201;}
                else if(method=="PUT"&&path.endsWith("/items")){++puts;status=500;}
                else if(method=="POST"&&path=="/me/playlists"){++creates;status=500;}
                QTimer::singleShot(0,&app,[=]{cb(status,result);});
            });
            importer.parse("Veruca Salt - Seether");importer.search();waitFor([&]{return !importer.busy();});expectCore(importer.setTargetPlaylist("abcdefghijklmnopqrstuv"),"existing playlist target");expectCore(importer.saveLocal("Adições locais","",false),"append local checkpoint");waitFor([&]{return !importer.busy();});
            importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(posts==1,"one append POST before lost receipt");expectCore(puts==0,"append never replaces remote items");expectCore(creates==0,"append never creates another playlist");expectCore(remote.size()==3,"lost append response was applied by fixture");expectCore(importer.details()["cloudUncertain"].toBool(),"lost append response marked for verification");
            drop=false;importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(posts==1&&puts==0&&creates==0&&remote.size()==3&&importer.details()["cloudComplete"].toBool(),"append resume verifies base plus suffix without duplicate or overwrite");
            expectCore(importer.details()["appendBase"].toList().size()==2&&remote[2].toMap()["uri"].toString()=="spotify:track:1234567890123456789012","existing prefix preserved and reviewed track appended");
            remote.clear();posts=0;drop=true;importer.parse("Veruca Salt - Seether");importer.search();waitFor([&]{return !importer.busy();});expectCore(importer.setTargetPlaylist("abcdefghijklmnopqrstuv"),"empty existing playlist target");expectCore(importer.saveLocal("Adição em playlist vazia","",false),"empty base checkpoint");waitFor([&]{return !importer.busy();});importer.sync(false);waitFor([&]{return !importer.busy();});drop=false;importer.sync(false);waitFor([&]{return !importer.busy();});
            expectCore(posts==1&&remote.size()==1&&importer.details()["appendBase"].toList().isEmpty()&&importer.details()["appendBaseReady"].toBool()&&importer.details()["cloudComplete"].toBool(),"empty remote base is distinguishable from an unconfirmed base and resumes without duplicates");
        }
        {   // Spec 0.18.2: artist-centred recovery, homonyms, technical errors, UserOverride and large lists.
            MusicCompanion music(nullptr,storage.path());int searches=0,artistSearches=0,albumCalls=0,albumTrackCalls=0;bool fail503=false,fail429=false;
            auto track=[](const QString &name,const QString &artist,const QString &artistId,const QString &uri){return QJsonObject{{"uri",uri},{"id",uri.mid(14)},{"name",name},
                {"artists",QJsonArray{QJsonObject{{"name",artist},{"id",artistId}}}},{"album",QJsonObject{{"name","Álbum"},{"album_type","album"}}},{"is_playable",true}};};
            TextPlaylistImport importer(&music,[&](const QByteArray &method,const QString &path,const QVariantMap &query,const QByteArray &,const QByteArray &,TextPlaylistImport::Reply cb,std::function<bool()>){
                expectCore(method=="GET","lookup never writes");int status=200;QJsonDocument result;const auto q=query.value("q").toString();
                if(path=="/search"&&query.value("type")=="artist"){++artistSearches;
                    result=QJsonDocument(QJsonObject{{"artists",QJsonObject{{"items",QJsonArray{QJsonObject{{"id","FFFFFFFFFFFFFFFFFFFFF1"},{"name","Free Energy"}},QJsonObject{{"id","XXXXXXXXXXXXXXXXXXXXX9"},{"name","Free Energy Orchestra"}}}}}}});}
                else if(path=="/search"){++searches;QJsonArray items;
                    if(fail503&&q.contains("Broken")){status=503;}
                    else if(fail429&&q.contains("Limited")){status=429;result=QJsonDocument(QJsonObject{{"error",QJsonObject{{"message","O Spotify limitou as consultas. Aguarde 40 s para tentar novamente."}}}});}
                    else if(q.contains("Something In Common")){items.append(track("Something In Common","Bobby Brown","BBBBBBBBBBBBBBBBBBBBB1","spotify:track:SSSSSSSSSSSSSSSSSSSSS1"));items.append(track("Something in Common","Kendra Morris","KKKKKKKKKKKKKKKKKKKKK1","spotify:track:SSSSSSSSSSSSSSSSSSSSS2"));}
                    else if(q.contains("Dream City")){items.append(track("Dream City","Balcony Sunrise","CCCCCCCCCCCCCCCCCCCCC1","spotify:track:DDDDDDDDDDDDDDDDDDDDD0"));}
                    else if(q.contains("Album example")){}
                    else if(q.contains("Song ")){const auto n=q.section("Song ",1).section('"',0,0).trimmed();items.append(track("Song "+n,"Free Energy","FFFFFFFFFFFFFFFFFFFFF1",QString("spotify:track:%1").arg(n.toInt(),22,10,QChar('0'))));}
                    else items.append(track("Girls Want Rock","Free Energy","FFFFFFFFFFFFFFFFFFFFF1","spotify:track:GGGGGGGGGGGGGGGGGGGGG1"));
                    if(status==200)result=QJsonDocument(QJsonObject{{"tracks",QJsonObject{{"items",items}}}});}
                else if(path.startsWith("/artists/")){++albumCalls;expectCore(path=="/artists/FFFFFFFFFFFFFFFFFFFFF1/albums","discography of the confirmed artist only");
                    result=QJsonDocument(QJsonObject{{"total",query.value("include_groups")=="appears_on"?0:1},{"items",query.value("include_groups")!="appears_on"?QJsonArray{QJsonObject{{"id","AAAAAAAAAAAAAAAAAAAAA1"},{"name","Dream City"},{"album_type","single"},{"images",QJsonArray{QJsonObject{{"url","https://i.scdn.co/image/dream"}}}}}}:QJsonArray{}}});}
                else if(path.startsWith("/albums/")){++albumTrackCalls;
                    QJsonArray shared{QJsonObject{{"uri","spotify:track:DDDDDDDDDDDDDDDDDDDDD1"},{"name","Dream City"},{"artists",QJsonArray{QJsonObject{{"name","Free Energy"},{"id","FFFFFFFFFFFFFFFFFFFFF1"}}}},{"is_playable",true}}};
                    for(int i=1;i<=20;++i)shared.append(track(QString("Album example %1").arg(i),"Free Energy","FFFFFFFFFFFFFFFFFFFFF1",QString("spotify:track:%1").arg(500+i,22,10,QChar('0'))));
                    result=QJsonDocument(QJsonObject{{"items",shared}});}
                else status=404;
                QTimer::singleShot(0,&app,[=]{cb(status,result);});
            });
            importer.setRequestSpacing(0);
            importer.parse("Free Energy - Something In Common\nFree Energy - Dream City\nFree Energy - Girls Want Rock");importer.search();waitFor([&]{return !importer.busy();});
            expectCore(albumCalls==0&&albumTrackCalls==0&&importer.selectedCount()==1&&importer.searchMetrics()["requests_attempted"].toInt()==4,
                       "fast pass keeps obscure references pending without spending discography calls");
            importer.investigate(1,true);waitFor([&]{return !importer.busy();});
            auto rows=importer.rows();auto common=rows[0].toMap(),dream=rows[1].toMap(),girls=rows[2].toMap();
            expectCore(artistSearches==1,"artist resolved once per import (cache)");
            expectCore(!common["selected"].toBool()&&common["choice"].toInt()==-1&&common["match"]=="NOT_FOUND"&&common["section"]=="wrongArtist","homonyms never marked as found");
            {int wrong=0;for(auto c:common["candidates"].toList())wrong+=c.toMap()["match"]=="WRONG_ARTIST";expectCore(wrong==2&&common["candidates"].toList().last().toMap()["match"]=="WRONG_ARTIST","other performers listed apart, last");}
            expectCore(dream["selected"].toBool()&&dream["match"]=="EXACT_MATCH"&&dream["candidates"].toList()[0].toMap()["album"]=="Dream City"&&
                       dream["candidates"].toList()[0].toMap()["image"]=="https://i.scdn.co/image/dream","discography recovers the requested artist's recording");
            expectCore(albumCalls>=2&&albumTrackCalls>=1&&girls["selected"].toBool(),"progressive lookup reached the discography");
            auto sum=importer.summary();expectCore(sum["selectedTotal"].toInt()+sum["pending"].toInt()+sum["ignoredTotal"].toInt()==3&&sum["selectedTotal"].toInt()==importer.selectedCount(),"counters derive from row state");
            // "Buscar pendentes" re-queries only unresolved references.
            const int before=searches;importer.search();waitFor([&]{return !importer.busy();});
            expectCore(searches==before&&importer.rows()[0].toMap()["requests"].toInt()>0&&importer.rows()[1].toMap()["selected"].toBool()&&importer.rows()[2].toMap()["selected"].toBool(),"pending search kept resolved rows");
            // Manual choice of a homonym is a UserOverride kept across searches.
            {int kendra=-1;const auto list=importer.rows()[0].toMap()["candidates"].toList();for(int i=0;i<list.size();++i)if(list[i].toMap()["uri"]=="spotify:track:SSSSSSSSSSSSSSSSSSSSS2")kendra=i;expectCore(kendra>=0,"homonym listed");importer.choose(0,kendra,true);}importer.search();waitFor([&]{return !importer.busy();});common=importer.rows()[0].toMap();
            expectCore(common["manual"].toBool()&&common["selected"].toBool()&&common["candidates"].toList()[common["choice"].toInt()].toMap()["uri"]=="spotify:track:SSSSSSSSSSSSSSSSSSSSS2","manual choice survives pending searches");
            importer.ignore(1);expectCore(importer.summary()["ignoredTotal"].toInt()==1&&importer.rows()[1].toMap()["section"]=="ignored","ignore is explicit");
            // Technical failure: LOOKUP_ERROR (never NOT_FOUND); 503 continues with the next row, 429 pauses the search.
            fail503=true;importer.parse("Free Energy - Broken Song\nFree Energy - Girls Want Rock");importer.search();waitFor([&]{return !importer.busy();});
            expectCore(importer.rows()[0].toMap()["match"]=="LOOKUP_ERROR"&&importer.rows()[0].toMap()["section"]=="error"&&importer.rows()[1].toMap()["selected"].toBool(),"503 marks one row and continues");
            fail503=false;importer.retry(0);waitFor([&]{return !importer.busy();});expectCore(importer.rows()[0].toMap()["match"]!="LOOKUP_ERROR","retry clears a transient error");
            fail429=true;importer.parse("Free Energy - Limited Song\nFree Energy - Girls Want Rock");importer.search();waitFor([&]{return !importer.busy();});
            expectCore(importer.rows()[0].toMap()["match"]=="LOOKUP_ERROR"&&importer.rows()[1].toMap()["match"]=="PENDING"&&importer.status().contains("pausada"),"rate limit pauses the remaining references");
            fail429=false;
            QString sharedList;for(int i=1;i<=20;++i)sharedList+=QString("Free Energy - Album example %1\n").arg(i);
            const int priorArtists=artistSearches,priorAlbums=albumCalls,priorTracks=albumTrackCalls;
            importer.parse(sharedList);importer.search();waitFor([&]{return !importer.busy();});
            expectCore(importer.selectedCount()==0&&importer.searchMetrics()["requests_attempted"].toInt()==20,"fast lookup holds album investigation");
            importer.refine();waitFor([&]{return !importer.busy();});
            expectCore(importer.selectedCount()==20&&artistSearches==priorArtists+1&&albumCalls==priorAlbums+1&&albumTrackCalls==priorTracks+1&&
                importer.searchMetrics()["requests_attempted"].toInt()==24,"twenty references share one artist resolution, one album track page and one spelling query");
            // A late reply for a cancelled lookup never touches the new draft.
            importer.parse("Free Energy - Dream City");importer.search();importer.choose(0,0,true);importer.cancel();importer.parse("Free Energy - Girls Want Rock");
            for(int i=0;i<20;++i)QCoreApplication::processEvents();expectCore(importer.rows().size()==1&&importer.rows()[0].toMap()["title"]=="Girls Want Rock"&&importer.selectedCount()==0,"stale lookup ignored");
            // 500 references, 300 direct matches and 200 unknowns.
            QString big;for(int i=0;i<500;++i)big+=QString("Free Energy - %1 %2\n").arg(i<300?"Song":"Missing").arg(i+1);
            const int albumsBefore=albumCalls,tracksBefore=albumTrackCalls,artistsBefore=artistSearches;
            QElapsedTimer timer;timer.start();importer.parse(big);importer.search();
            {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<60000){QCoreApplication::processEvents();}}
            expectCore(!importer.busy()&&importer.selectedCount()==300&&importer.summary()["total"].toInt()==500&&
                       importer.summary()["pending"].toInt()==200&&albumCalls==albumsBefore&&albumTrackCalls==tracksBefore&&
                       artistSearches==artistsBefore+1&&importer.searchMetrics()["requests_attempted"].toInt()==501,
                       "500 references, 501 requests, one artist resolution and no discography calls");
            for(int i=300;i<500;++i)expectCore(importer.rows()[i].toMap()["match"]=="PENDING_DEEP_SEARCH","untested absence stays pending");
            std::cout<<"TEXT_PLAYLIST_500_MS "<<timer.elapsed()<<" requests "<<importer.searchMetrics()["requests_attempted"].toInt()<<"\n";
            QTemporaryDir draftStorage;
            importer.setDraftFolder(draftStorage.path());
            QString interrupted;
            for(int i=1;i<=500;++i)interrupted+=i==211?"Free Energy - Limited Song\n":QString("Free Energy - Song %1\n").arg(i);
            fail429=true;
            importer.parse(interrupted);importer.search();waitFor([&]{return !importer.busy();},"500-reference pause timed out",20000);
            expectCore(importer.selectedCount()==210&&importer.summary()["pending"].toInt()==290&&
                importer.searchMetrics()["requests_attempted"].toInt()==212,"429 stops the batch at 210 selections");
            auto draft=importer.draftId();
            expectCore(importer.saveLocal("Seleção parcial",{},false),"partial save accepted");
            waitFor([&]{return !importer.busy();},"210-track partial save timed out",20000);
            expectCore(importer.savedId()!=draft&&music.playlistTracks(importer.savedId()).size()==210,"partial playlist has only selected tracks");
            expectCore(importer.loadDraft(draft)&&importer.selectedCount()==210&&importer.summary()["pending"].toInt()==290&&
                importer.rows()[210].toMap()["title"]=="Limited Song"&&importer.rows().last().toMap()["title"]=="Song 500",
                "partial export keeps the full ordered draft and both counts");
        }
        {   // 0.28.0: outro nome do mesmo artista, perfil fixado sem gastar consultas e sugestões ao digitar.
            MusicCompanion music(nullptr,storage.path());int calls=0,typed=0;bool paused=false,hold=false;QString lastTyped;std::function<void()> held;
            const QString hana="HANAHANAHANAHANAHANA01",band="BANDBANDBANDBANDBAND02";
            auto track=[](const QString &name,const QString &artist,const QString &artistId,const QString &uri,const QString &album){return QJsonObject{{"uri","spotify:track:"+uri},{"id",uri},{"name",name},
                {"artists",QJsonArray{QJsonObject{{"name",artist},{"id",artistId}}}},{"album",QJsonObject{{"name",album},{"album_type","album"},{"release_date","2026-01-01"}}},{"is_playable",true}};};
            QTemporaryDir draftStorage;
            TextPlaylistImport importer(&music,[](const QByteArray &,const QString &,const QVariantMap &,const QByteArray &,const QByteArray &,TextPlaylistImport::Reply,std::function<bool()>){expectCore(false,"lookups use the quota-aware transport");});
            importer.setLookupTransport([&](const QString &path,const QVariantMap &query,TextPlaylistImport::Reply cb,std::function<bool()>,std::function<void()> sent,bool manual){
                sent();++calls;const auto q=query["q"].toString();const bool suggestion=query["limit"].toInt()==5;if(suggestion){++typed;lastTyped=q;expectCore(!manual&&path=="/search","typing never probes a paused service");}
                QJsonArray items;QJsonObject out;
                if(path=="/search"&&query["type"]=="artist")out={{"artists",QJsonObject{{"items",suggestion?QJsonArray{QJsonObject{{"id",band},{"name","Bandona"}}}:QJsonArray{}}}}};
                else if(path=="/search"){
                    if(q.contains("ICONIC"))items.append(track("ICONIC",QString::fromUtf8("花冷え。"),hana,"ICONICICONICICONICIC001","HOT TOPIC"));
                    else if(q.contains("NEET GAME"))items.append(track("NEET GAME",QString::fromUtf8("花冷え。"),hana,"NEETNEETNEETNEETNEE002","NEET GAME"));
                    else if(q.contains("Matcha"))items.append(track(QString::fromUtf8("抹茶日和"),QString::fromUtf8("花冷え。"),hana,"MATCHAMATCHAMATCHAM003","UMAMI"));
                    else if(q.contains("Slow"))items.append(track("Slow Song - Live","Bandona",band,"SLOWSLOWSLOWSLOWSLO004","Live at Home"));
                    else if(q.contains("sumi"))items.append(track("Sumida",QString::fromUtf8("花冷え。"),hana,"SUMISUMISUMISUMISUM005","UMAMI"));
                    out={{"tracks",QJsonObject{{"items",items}}}};
                }else out={{"items",items},{"total",0}};
                auto answer=[cb,out]{cb(200,QJsonDocument(out));};if(suggestion&&hold)held=answer;else QTimer::singleShot(0,&app,answer);
            },[&]{return paused?QVariantMap{{"error",QVariantMap{{"message","O Spotify pausou as consultas."}}},{"retry_allowed",false}}:QVariantMap{};},[]{return 1;});
            importer.setRequestSpacing(0);importer.setDraftFolder(draftStorage.filePath("drafts"));
            importer.parse("HANABIE. - ICONIC\nHANABIE. - NEET GAME\nHANABIE. - Perfect Matcha Day\nHANABIE. - Sem Resultado\nBandona - Slow Song");
            importer.search();waitFor([&]{return !importer.busy();});
            expectCore(calls==5&&importer.selectedCount()==0&&importer.status().contains("Investigar pend"),"fast pass: one request per line, the status says what to do next");
            expectCore(importer.profileHints().size()==1&&importer.profileHints()[0].toMap()["id"]==hana&&importer.profileHints()[0].toMap()["artist"]=="HANABIE.","profile under another name offered once");
            const auto log=importer.searchLog();expectCore(log.contains("0 selecionadas, 5 pendentes")&&log.contains("fixe o perfil em Grava")&&log.contains("Nada veio na primeira consulta"),"log advice follows the cause");
            const auto hint=importer.profileHints()[0].toMap();
            expectCore(!importer.pinProfile("HANABIE.","curto","x")&&importer.pinProfile("HANABIE.",hint["id"].toString(),hint["name"].toString()),"hint accepted");
            expectCore(importer.selectedCount()==2&&calls==5,"identical titles solved with what was already loaded");
            waitFor([&]{return !importer.busy();});
            expectCore(calls==5&&importer.selectedCount()==2,"the line without recordings of that profile is retried from the recent answer");
            {const auto matcha=importer.rows()[2].toMap();expectCore(!matcha["selected"].toBool()&&matcha["match"]=="AMBIGUOUS"&&matcha["reason"].toString().contains("confirme"),"title in another alphabet waits for confirmation");
             expectCore(matcha["trace"].toStringList().last().contains("sem consulta"),"the review is explained in the log");}
            expectCore(importer.profileHints().isEmpty()&&importer.pins().size()==1,"hint gone after pinning");
            // Sugestões: abrir e filtrar o que já veio não consulta; escolher também não.
            const int before=calls;
            importer.openSuggestions(2);expectCore(importer.suggestions().size()>0&&importer.suggestions()[0].toMap()["uri"]=="spotify:track:MATCHAMATCHAMATCHAM003","the line's own recordings are offered on opening");
            importer.typeSuggestion(false,"matcha");expectCore(importer.suggestions()[0].toMap()["title"]==QString::fromUtf8("抹茶日和")&&importer.suggestions()[0].toMap()["caution"].toString().isEmpty(),"found by the pasted words");
            expectCore(importer.chooseSuggestion("spotify:track:MATCHAMATCHAMATCHAM003")&&calls==before,"choosing a suggestion is free");
            {const auto matcha=importer.rows()[2].toMap();expectCore(matcha["selected"].toBool()&&matcha["manual"].toBool()&&matcha["candidates"].toList()[matcha["choice"].toInt()].toMap()["reason"].toString().startsWith("Escolhida por sugest"),"manual choice with its origin");}
            // Pausa de digitação: uma consulta, texto com o artista, resposta aplicada.
            importer.openSuggestions(3);importer.typeSuggestion(false,"su");importer.typeSuggestion(false,"sum");importer.typeSuggestion(false,"sumi");
            QCoreApplication::processEvents();expectCore(typed==0,"no request while typing");
            waitFor([&]{return typed==1&&!importer.suggestions().isEmpty();});expectCore(lastTyped=="sumi HANABIE.","plain text with the artist");
            expectCore(importer.suggestions()[0].toMap()["uri"]=="spotify:track:SUMISUMISUMISUMISUM005"&&importer.searchMetrics()["autocomplete_remote_requests"].toInt()==1,"answer shown and counted");
            importer.askSuggestions();QCoreApplication::processEvents();expectCore(typed==1,"the same text is not asked twice");
            // Janela fechada com a consulta no ar: nada reaparece e a próxima ainda funciona.
            hold=true;importer.typeSuggestion(false,"outra coisa");waitFor([&]{return bool(held);});importer.closeSuggestions();held();expectCore(importer.suggestions().isEmpty()&&typed==2,"late answer ignored after closing");
            hold=false;importer.openSuggestions(3);importer.typeSuggestion(true,"bandon");
            expectCore(importer.suggestions().size()==1&&importer.suggestions()[0].toMap()["kind"]=="artist","artist field suggests names");
            importer.useArtistSuggestion(band,"Bandona","Slow Song");expectCore(!importer.suggestions().isEmpty()&&importer.suggestions()[0].toMap()["caution"].toString().contains("outra vers"),"live recording is flagged");
            // Bloqueio: só o que já está carregado.
            paused=true;const int quiet=calls;importer.typeSuggestion(false,"nada parecido");{QElapsedTimer t;t.start();while(t.elapsed()<600)QCoreApplication::processEvents();}
            expectCore(calls==quiet&&importer.suggestionStatus().contains("pausa"),"no request during a Spotify pause");
            importer.closeSuggestions();expectCore(importer.editAndSearch(3,"HANABIE.","Sumida")&&!importer.busy()&&calls==quiet&&importer.rows()[3].toMap()["title"]=="Sumida"&&importer.status().contains("sem buscar"),"a paused service keeps the correction");
            paused=false;expectCore(importer.editAndSearch(4,"Bandona","Slow Song")&&importer.busy(),"save and search starts at once");waitFor([&]{return !importer.busy();});
            expectCore(calls==quiet&&importer.rows()[4].toMap()["match"]=="ALTERNATE_VERSION"&&!importer.rows()[4].toMap()["selected"].toBool()&&importer.rows()[4].toMap()["candidates"].toList()[0].toMap()["safe"]==false,"live recording is never selected alone; the answer came from the cache");
            // Fixar a partir de uma gravação com outro nome; sem identificador, explica em vez de falhar calado.
            expectCore(importer.searchLog().contains("3 selecionadas (2 autom"),"log separates automatic and manual choices");
            expectCore(importer.saveDraft("Perfis")&&importer.loadDraft(importer.draftId())&&importer.pins().size()==1&&importer.selectedCount()==3,"pins and choices survive the draft");
            importer.openSuggestions(3);importer.typeSuggestion(false,"iconic");expectCore(!importer.suggestions().isEmpty(),"a reopened draft feeds the suggestions");importer.closeSuggestions();
            importer.unpinArtist("HANABIE.");expectCore(importer.pins().isEmpty()&&importer.pinArtist(0,0)&&importer.pins().first().toMap()["name"]==QString::fromUtf8("花冷え。"),"pin from a recording with another name");
            waitFor([&]{return !importer.busy();});
        }
        {   // Relato do usuário: rascunho com 500 músicas, 17 sem resultado e 17 novas que nunca entravam.
            MusicCompanion music(nullptr,storage.path());QTemporaryDir draftStorage;int calls=0;
            TextPlaylistImport importer(&music,[](const QByteArray &,const QString &,const QVariantMap &,const QByteArray &,const QByteArray &,TextPlaylistImport::Reply,std::function<bool()>){expectCore(false,"lookups use the quota-aware transport");});
            importer.setLookupTransport([&](const QString &path,const QVariantMap &query,TextPlaylistImport::Reply cb,std::function<bool()>,std::function<void()> sent,bool){
                sent();++calls;const auto q=query["q"].toString();QJsonArray items;static const QRegularExpression number("(Song|Fresh) (\\d+)");const auto m=number.match(q);
                if(path=="/search"&&query["type"]=="track"&&m.hasMatch()){const auto id=QString("%1%2").arg(m.captured(1)=="Song"?"SONG":"NEWS").arg(m.captured(2),18,QChar('0'));
                    items.append(QJsonObject{{"uri","spotify:track:"+id},{"id",id},{"name",m.captured(1)+" "+m.captured(2)},{"artists",QJsonArray{QJsonObject{{"name","Band"},{"id","BANDBANDBANDBANDBAND01"}}}},{"album",QJsonObject{{"name","Disc"},{"album_type","album"}}},{"is_playable",true}});}
                const auto out=query["type"]=="artist"?QJsonObject{{"artists",QJsonObject{{"items",QJsonArray{QJsonObject{{"id","BANDBANDBANDBANDBAND01"},{"name","Band"}}}}}}}:QJsonObject{{"tracks",QJsonObject{{"items",items}}}};
                QTimer::singleShot(0,&app,[cb,out]{cb(200,QJsonDocument(out));});
            },[]{return QVariantMap{};},[]{return 1;});
            importer.setRequestSpacing(0);importer.setDraftFolder(draftStorage.filePath("drafts"));
            QString list,fresh;for(int i=1;i<=500;++i)list+=QString("Band - %1 %2\n").arg(i<=483?"Song":"Missing").arg(i);for(int i=1;i<=17;++i)fresh+=QString("Band - Fresh %1\n").arg(i);
            QElapsedTimer full;full.start();importer.parse(list);importer.search();while(importer.busy()&&full.elapsed()<60000)QCoreApplication::processEvents();
            std::cout<<"TEXT_PLAYLIST_FULL_MS "<<full.elapsed()<<"\n";expectCore(importer.selectedCount()==483&&importer.saveDraft("Quinhentas")&&importer.loadDraft(importer.draftId()),"draft with 17 lines missing");
            expectCore(!importer.addBatch(list,0,{},"add",{},false)&&!importer.busy(),"an unchanged list adds nothing and starts no search");
            const int before=calls;expectCore(importer.addBatch(fresh,0,{},"replace",{},false),"replacing in a full list");waitFor([&]{return !importer.busy();},"replacements",20000);
            expectCore(importer.selectedCount()==500&&calls-before<=18&&importer.summary()["active"].toInt()==500&&importer.overLimit().isEmpty(),"17 new songs take the place of the missing ones");
            expectCore(importer.undoLastBatch()&&importer.selectedCount()==483&&importer.addBatch(fresh,0,{},"add",{},false),"adding beyond 500 lines");waitFor([&]{return !importer.busy();},"additions",20000);
            expectCore(importer.rows().size()==517&&importer.selectedCount()==500&&importer.overLimit().isEmpty(),"the review may be longer than the playlist");
            expectCore(importer.addBatch("Band - Fresh 90\nBand - Fresh 91",0,{},"add",{},false),"beyond the playlist size");waitFor([&]{return !importer.busy();},"two more",20000);
            expectCore(importer.selectedCount()==502&&importer.overLimit().contains("Desmarque 2 m")&&!importer.saveLocal("Quinhentas","",false)&&importer.status().contains("Desmarque 2 m")&&importer.savedId().isEmpty(),"the limit is explained when saving");
            importer.choose(0,0,false);importer.choose(1,0,false);expectCore(importer.saveLocal("Quinhentas","",false),"500 songs are saved");waitFor([&]{return !importer.busy();},"saving",20000);
            expectCore(music.playlistDetails(importer.savedId())["count"].toInt()==500||music.playlistTracks(importer.savedId()).size()==500,"500 songs in the saved playlist");
        }
        {   // V3.1: drafts (save, reopen after restart, discard, two drafts, storage failure) and more songs for the same list.
            QTemporaryDir draftStorage;const QString drafts=draftStorage.filePath("text-drafts");
            auto idFor=[](const QString &v){const auto h=QCryptographicHash::hash(v.toUtf8(),QCryptographicHash::Md5).toHex();QString out;for(auto c:h)if(out.size()<22)out+=QChar(c);while(out.size()<22)out+='Z';return out;};
            QMap<QString,int> searchesByTitle;int failTitle=0;
            auto server=[&](const QByteArray &method,const QString &path,const QVariantMap &query,const QByteArray &,const QByteArray &,TextPlaylistImport::Reply cb,std::function<bool()>){
                expectCore(method=="GET","lookup never writes");int status=200;QJsonObject out;const auto q=query.value("q").toString();
                auto track=[&](const QString &title,const QString &artist,const QString &artistId,const QString &album){return QJsonObject{{"uri","spotify:track:"+idFor(artist+"|"+title+"|"+album)},{"id",idFor(artist+"|"+title+"|"+album)},{"name",title},
                    {"artists",QJsonArray{QJsonObject{{"name",artist},{"id",artistId}}}},{"album",QJsonObject{{"name",album},{"album_type","album"}}},{"is_playable",true}};};
                if(path=="/search"&&query.value("type")=="artist"){
                    QJsonArray items;if(q.contains("Scrawl")){items.append(QJsonObject{{"id",idFor("Scrawl A")},{"name","Scrawl"}});items.append(QJsonObject{{"id",idFor("Scrawl B")},{"name","Scrawl"}});}
                    else{const auto name=QRegularExpression("artist:\"([^\"]+)\"").match(q).captured(1);items.append(QJsonObject{{"id",idFor(name)},{"name",name}});}
                    out={{"artists",QJsonObject{{"items",items}}}};
                } else if(path=="/search"){
                    const auto m=QRegularExpression("^track:\"([^\"]+)\" artist:\"([^\"]+)\"$").match(q);QJsonArray items;
                    if(m.hasMatch()){const auto title=m.captured(1),artist=m.captured(2);searchesByTitle[title]++;
                        if(failTitle>0&&title.startsWith("Broken")){status=503;--failTitle;}
                        else if(artist=="Scrawl"){items.append(track(title,"Scrawl",idFor("Scrawl A"),"Nature Film"));items.append(track(title,"Scrawl",idFor("Scrawl B"),"Smallmouth"));}
                        else if(!title.startsWith("Missing")&&!title.startsWith("Broken"))items.append(track(title,artist,idFor(artist),"Álbum"));}
                    out={{"tracks",QJsonObject{{"items",items}}}};
                } else if(path.startsWith("/artists/")){
                    QJsonArray items;if(query.value("include_groups")!="appears_on"){if(path.contains(idFor("Scrawl A")))items.append(QJsonObject{{"id",idFor("Nature Film")},{"name","Nature Film"},{"album_type","album"}});
                        if(path.contains(idFor("Scrawl B")))items.append(QJsonObject{{"id",idFor("Smallmouth")},{"name","Smallmouth"},{"album_type","album"}});}
                    out={{"items",items},{"total",int(items.size())}};
                } else if(path.startsWith("/albums/")){
                    QJsonArray items;if(path.contains(idFor("Nature Film"))){items.append(track("Charles","Scrawl",idFor("Scrawl A"),"Nature Film"));items.append(track("Other A","Scrawl",idFor("Scrawl A"),"Nature Film"));}
                    if(path.contains(idFor("Smallmouth"))){items.append(track("Charles","Scrawl",idFor("Scrawl B"),"Smallmouth"));items.append(track("Other B","Scrawl",idFor("Scrawl B"),"Smallmouth"));}
                    for(qsizetype k=0;k<items.size();++k){auto o=items[k].toObject();o.remove("album");items[k]=o;}
                    out={{"items",items},{"total",int(items.size())}};
                } else status=404;
                QTimer::singleShot(0,&app,[=]{cb(status,QJsonDocument(out));});
            };
            MusicCompanion music(nullptr,storage.path());
            auto list=[](int from,int to,const QString &prefix){QString t;for(int i=from;i<=to;++i)t+=QString("Banda %1 - %2 %3\n").arg(i%17).arg(prefix).arg(i);return t;};
            QString two;for(int i=1;i<=200;++i)two+=QString("Banda %1 - %2 %3\n").arg(i%17).arg(i%67==0||i==13||i==150?"Missing":"Song").arg(i);
            QVariantList savedRows;QString firstDraft;
            {
                TextPlaylistImport importer(&music,server);importer.setRequestSpacing(0);importer.setDraftFolder(drafts);
                importer.parse(two);importer.search();{QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<60000)QCoreApplication::processEvents();}
                const int selected=importer.selectedCount();const int pending=importer.summary()["pending"].toInt();
                expectCore(selected==196&&pending==4&&importer.dirty(),"200 references with pending lines");
                importer.choose(0,0,false);   // a manual decision that must survive
                expectCore(importer.saveDraft("Ohio teste")&&!importer.dirty()&&importer.drafts().size()==1,"DRAFT: explicit save confirmed");
                firstDraft=importer.draftId();savedRows=importer.rows();
                auto d=importer.drafts()[0].toMap();expectCore(d["name"]=="Ohio teste"&&d["total"].toInt()==200&&d["selected"].toInt()==195&&d["pending"].toInt()==4,"draft list shows name and counters");
                importer.ignore(5);expectCore(importer.dirty(),"later change is unsaved");
                importer.discardChanges();expectCore(importer.rows().isEmpty()&&importer.drafts().size()==1,"DRAFT-04: discard keeps the saved draft");
            }
            {   // DRAFT-02: another process instance (restart) restores order, choices and pendings exactly.
                TextPlaylistImport importer(&music,server);importer.setRequestSpacing(0);importer.setDraftFolder(drafts);
                expectCore(importer.drafts().size()==1&&importer.loadDraft(firstDraft),"draft reopened after restart");
                const auto rows=importer.rows();expectCore(rows.size()==savedRows.size(),"same number of references");
                bool same=true;for(int i=0;i<rows.size();++i){const auto a=rows[i].toMap(),b=savedRows[i].toMap();const auto ca=a["candidates"].toList(),cb=b["candidates"].toList();
                    same&=a["requestId"]==b["requestId"]&&a["title"]==b["title"]&&a["selected"]==b["selected"]&&a["manual"]==b["manual"]&&a["match"]==b["match"]&&a["choice"]==b["choice"]&&
                        (a["choice"].toInt()<0||ca[a["choice"].toInt()].toMap()["uri"]==cb[b["choice"].toInt()].toMap()["uri"]);}
                expectCore(same&&importer.selectedCount()==195&&!importer.dirty(),"order, manual choice, matches and track URIs restored");
                {   // 0.27.0: the reopened draft still explains each line, and the file has exactly the shown text.
                    const auto log=importer.searchLog(),path=storage.filePath("log.txt");
                    expectCore(importer.hasSearchLog()&&log.contains("Lista: Ohio teste")&&log.contains("200 músicas: 195 selecionadas, 4 pendentes, 1 ignoradas")&&log.contains("O que foi consultado:")&&!log.contains("sem registro"),"log keeps reasons and queries after a restart");
                    const auto suggested=importer.searchLogFile().fileName();expectCore(suggested.startsWith("log-busca - Ohio teste - ")&&suggested.endsWith(".txt"),"suggested log name");
                    expectCore(importer.saveSearchLog(QUrl::fromLocalFile(path)),"log saved");QFile f(path);expectCore(f.open(QIODevice::ReadOnly)&&f.readAll()==importer.searchLog().toUtf8()&&importer.status().contains("log.txt"),"log file content");
                    expectCore(!importer.saveSearchLog(QUrl::fromLocalFile(storage.path()))&&!importer.saveSearchLog(QUrl("https://example.com/log.txt")),"invalid destination refused");
                    expectCore(!importer.dirty(),"saving the log does not change the draft");
                }
                // APPEND-01: three more songs; only the new lines are searched; old choices untouched.
                searchesByTitle.clear();
                expectCore(importer.addBatch("Nova A - Extra 1\nNova B - Extra 2\nNova C - Extra 3",0,{},"add",{},false),"batch added");
                {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                auto sum=importer.summary();
                expectCore(sum["total"].toInt()==203&&importer.selectedCount()==198&&searchesByTitle.keys()==QStringList({"Extra 1","Extra 2","Extra 3"}),"APPEND-01: 203 lines, only the new ones searched");
                expectCore(!importer.rows()[0].toMap()["selected"].toBool()&&importer.rows()[0].toMap()["manual"].toBool(),"manual decision kept after append");
                // APPEND-03/04: duplicate reference and the same list pasted twice.
                auto preview=importer.previewBatch("Banda 1 - Song 1\nNova D - Extra 4",0,{});
                expectCore(preview["count"].toInt()==2&&preview["duplicates"].toList().size()==1&&preview["newCount"].toInt()==1,"APPEND-03: duplicate detected before adding");
                expectCore(importer.previewBatch("Nova A - Extra 1\nNova B - Extra 2\nNova C - Extra 3",0,{})["repeatedList"].toBool(),"the same list is recognised");
                expectCore(!importer.addBatch("Nova A - Extra 1\nNova B - Extra 2\nNova C - Extra 3",0,{},"add",{},false)&&importer.summary()["total"].toInt()==203,"APPEND-04: no silent second copy");
                expectCore(importer.addBatch("Banda 1 - Song 1\nNova D - Extra 4",0,{},"add",{},false),"duplicates skipped, new song added");
                {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                expectCore(importer.summary()["total"].toInt()==204,"only the new reference appended");
                expectCore(importer.undoLastBatch()&&importer.summary()["total"].toInt()==203&&importer.selectedCount()==198,"undo the last import only");
                // Recording already selected on an earlier line: not selected twice by accident.
                expectCore(importer.addBatch("Banda 2 - Song 2",0,{},"add",{},true),"intentional duplicate accepted for review");
                {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                const auto dup=importer.rows().last().toMap();
                expectCore(!dup["selected"].toBool()&&dup["duplicateOf"].toInt()>0&&dup["section"]=="duplicate","same track URI flagged as already in the playlist");
                expectCore(importer.undoLastBatch(),"undo duplicate");
                // APPEND-02/07: replace pending lines; a replacement that is not found stays pending and can be undone.
                const int pendingBefore=importer.summary()["pending"].toInt();
                failTitle=99;
                QVariantList notFound;for(auto v:importer.rows())if(v.toMap()["match"]=="PENDING_DEEP_SEARCH"&&notFound.size()<3)notFound<<v.toMap()["requestId"];
                expectCore(notFound.size()==3&&importer.addBatch("Nova E - Extra 5\nNova F - Missing 6\nNova G - Broken 7",0,{},"replace",notFound,false),"replacement batch mapped to chosen pending lines");
                {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                sum=importer.summary();
                expectCore(sum["replacedTotal"].toInt()==3&&sum["active"].toInt()==203&&sum["total"].toInt()==206&&importer.selectedCount()==199,"APPEND-02: active lines kept, three replaced, one valid substitute");
                int failed=0,missing=0;for(auto v:importer.rows()){const auto r=v.toMap();if(r["title"]=="Broken 7"&&r["match"]=="LOOKUP_ERROR")++failed;if(r["title"]=="Missing 6"&&r["selected"].toBool()==false&&r["replacementOf"].toInt()>0)++missing;}
                expectCore(failed==1&&missing==1&&sum["pending"].toInt()==pendingBefore-1,"APPEND-06/07: failure and not-found substitutes stay pending; old lines untouched");
                expectCore(importer.undoLastBatch()&&importer.summary()["replacedTotal"].toInt()==0&&importer.summary()["total"].toInt()==203,"replacement undone");
                failTitle=0;
                // Saved again and reopened: the third batch survives.
                expectCore(importer.saveDraft()&&importer.batches().size()==2,"draft with two batches saved");
            }
            {   // DRAFT-05: a second draft; deleting one keeps the other. DRAFT-03: storage failure is reported, not claimed.
                TextPlaylistImport importer(&music,server);importer.setRequestSpacing(0);importer.setDraftFolder(drafts);
                importer.parse("Scrawl - Charles\nScrawl - Clock Song");importer.search();{QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                auto row=importer.rows()[0].toMap();
                expectCore(row["match"]=="ARTIST_AMBIGUOUS"&&row["section"]=="ambiguous"&&!row["selected"].toBool(),"two Scrawl profiles without shared discography stay to review");
                int b=-1;const auto cands=row["candidates"].toList();for(int i=0;i<cands.size();++i)if(cands[i].toMap()["album"]=="Smallmouth")b=i;
                expectCore(b>=0&&importer.pinArtist(0,b),"profile pinned for the list");
                {QElapsedTimer t;t.start();while(importer.busy()&&t.elapsed()<20000)QCoreApplication::processEvents();}
                for(auto v:importer.rows()){const auto r=v.toMap();const auto c=r["candidates"].toList();expectCore(r["selected"].toBool()&&c[r["choice"].toInt()].toMap()["album"]=="Smallmouth","pinned profile applied to every Scrawl line");}
                expectCore(importer.saveDraft("Segundo")&&importer.drafts().size()==2,"second draft");
                const QString second=importer.draftId();
                TextPlaylistImport other(&music,server);other.setDraftFolder(drafts);
                QString first;for(auto v:other.drafts())if(v.toMap()["id"]!=second)first=v.toMap()["id"].toString();
                expectCore(other.deleteDraft(first)&&other.drafts().size()==1&&other.loadDraft(second)&&other.rows().size()==2&&other.pins().size()==1,"DRAFT-05: deleting one draft keeps the other, pins included");
                QFile blocker(draftStorage.filePath("blocked"));expectCore(blocker.open(QIODevice::WriteOnly),"blocker");blocker.close();
                other.setDraftFolder(draftStorage.filePath("blocked")+"/inside");other.ignore(1);
                expectCore(!other.saveDraft()&&other.status().contains("Não foi possível salvar")&&other.dirty(),"DRAFT-03: storage failure is not reported as saved");
                // Autosave protects a crash without replacing the explicit question.
                other.setDraftFolder(drafts);other.ignore(0);{QElapsedTimer t;t.start();while(!QFileInfo::exists(drafts+"/"+second+".autosave.json")&&t.elapsed()<6000)QCoreApplication::processEvents();}
                expectCore(QFileInfo::exists(drafts+"/"+second+".autosave.json"),"autosave copy written");
            }
            {   TextPlaylistImport after(&music,server);after.setDraftFolder(drafts);bool recovery=false;for(auto v:after.drafts())recovery|=v.toMap()["recovery"].toBool();
                expectCore(recovery,"interrupted session offered as automatic recovery");}
            {   // V4: the Ohio-shaped draft finishes after adding twelve recordings to a library above 3,000.
                QVariantList oldCatalog;
                for(int i=0;i<3001;++i){
                    oldCatalog.append(QVariantMap{{"provider","Internet Archive"},{"id","old-"+QString::number(i)},
                                                 {"title","Old fixture "+QString::number(i)}});
                }
                music.rememberTracks(oldCatalog);
                TextPlaylistImport ohio(&music,server);
                ohio.setRequestSpacing(0);
                ohio.setDraftFolder(drafts);
                QString text;
                for(int i=1;i<=200;++i)text+=QString("Banda %1 - %2 %3\n").arg(i%17)
                        .arg(i<=188?"Song":"Missing").arg(i);
                ohio.parse(text);
                ohio.search();
                {QElapsedTimer time;time.start();while(ohio.busy()&&time.elapsed()<60000)QCoreApplication::processEvents();}
                expectCore(ohio.selectedCount()==188&&ohio.saveDraft("Ohio V4 sintético"),"V4 draft starts with 188 selected");
                QVariantList pending;
                for(auto row:ohio.rows())if(!row.toMap()["selected"].toBool())pending<<row.toMap()["requestId"];
                expectCore(pending.size()==12&&ohio.addBatch(list(201,212,"Extra"),0,{},"replace",pending,false),"V4 replaces twelve pendings");
                waitFor([&]{return !ohio.busy();});
                expectCore(ohio.selectedCount()==200,"all 200 references became selected");
                const auto draft=ohio.draftId();
                expectCore(ohio.saveLocal("Ohio V4 sintético","",true),"V4 local save accepted");
                waitFor([&]{return !ohio.busy();});
                expectCore(ohio.savedId()==draft&&music.playlistTracks(draft).size()==200,"Ohio V4 durable local playlist");
                expectCore(!QFileInfo::exists(drafts+"/"+draft+".json"),"finished draft cleared only after commit");
            }

        }
        {MusicCompanion reopened(nullptr,storage.path());expectCore(reopened.playlistTracks(saved).size()==2&&reopened.playlistDetails(saved)["description"]=="Descrição","playlist/description persistence");
         const auto expected=reopened.playlistDetails(saved);auto backup=QUrl::fromLocalFile(storage.filePath("roundtrip.tonal-backup.json"));
         expectCore(reopened.exportBackup(backup),"imported playlist backup export");waitFor([&]{return !reopened.backupBusy();});reopened.deletePlaylist(saved);
         expectCore(reopened.restoreBackup(backup),"imported playlist backup restore");waitFor([&]{return !reopened.backupBusy();});expectCore(reopened.playlistTracks(saved).size()==2,"backup restore lost intentional reprise");
         const auto actual=reopened.playlistDetails(saved);for(auto field:{"description","cover","spotifyId","syncedCount","coverSynced","cloudComplete"})expectCore(actual[field]==expected[field],"backup lost imported playlist metadata");}
        QTemporaryDir blocked;QFile blocker(blocked.filePath("file-not-folder"));expectCore(blocker.open(QIODevice::WriteOnly),"disk failure fixture");blocker.close();
        {MusicCompanion failed(nullptr,blocker.fileName());int writes=0;TextPlaylistImport importer(&failed,[&](const auto &,const auto &,const auto &,const auto &,const auto &,auto,auto){++writes;});
         QVariantMap t{{"provider","Spotify"},{"id","spotify:track:1234567890123456789012"},{"uri","spotify:track:1234567890123456789012"},{"title","Seether"}};
         auto id=failed.importPlaylist("Falha de disco","",QString(),{t});expectCore(importer.loadSaved(id),"failed-disk draft still accessible");importer.sync(false);waitFor([&]{return !importer.busy();});expectCore(writes==0,"external write occurred before durable local checkpoint");}
        // 0.20.0: exportação TXT/CSV grava um arquivo por playlist, sem sobrescrever e com o nome saneado.
        {QTemporaryDir out;QFile existing(out.filePath("Rock_90.csv"));expectCore(existing.open(QIODevice::WriteOnly),"export fixture");existing.write("antigo");existing.close();
         const QVariantMap track{{"title","Seether"},{"artists",QStringList{"Veruca Salt","Convidado"}},{"album","American Thighs"},{"releaseDate","1994"},{"uri","spotify:track:1234567890123456789012"},{"provider","Spotify"},{"durationMs",196000},{"explicit",false}};
         const QVariantList lists{QVariantMap{{"name","Rock/90"},{"source","Spotify"},{"tracks",QVariantList{track,track}}},QVariantMap{{"name","Rock/90"},{"tracks",QVariantList{track}}}};
         auto result=tonal::playlist::writePlaylistExports(lists,out.path(),true,true,"03/12/2026 10:00");
         const auto written=result["written"].toList();
         expectCore(result["ok"].toBool()&&written.size()==2&&result["tracks"].toInt()==3,"export writes one CSV per playlist");
         expectCore(QFileInfo(written[0].toString()).fileName()=="Rock_90 (2).csv"&&QFileInfo(written[1].toString()).fileName()=="Rock_90 (3).csv","export never overwrites existing names");
         QFile first(written[0].toString());expectCore(first.open(QIODevice::ReadOnly),"export readable");const auto bytes=first.readAll();
         expectCore(bytes.startsWith("\xEF\xBB\xBF" "posicao;musica;artistas")&&bytes.contains("1;Seether;Veruca Salt, Convidado;American Thighs;1994;3:16;196000")&&bytes.count("\r\n")==3,"export CSV with semicolons, BOM and one row per occurrence");
         QFile old(existing.fileName());expectCore(old.open(QIODevice::ReadOnly)&&old.readAll()=="antigo","existing file preserved");
         auto text=tonal::playlist::writePlaylistExports({lists[1]},out.path(),false,false,"03/12/2026 10:00");
         QFile txt(text["written"].toList().value(0).toString());expectCore(txt.open(QIODevice::ReadOnly)&&txt.readAll().contains("# Rock/90\r\n# 1 música")&&txt.fileName().endsWith("Rock_90.txt"),"export TXT keeps the real name in the header");
         auto missing=tonal::playlist::writePlaylistExports(lists,out.filePath("nao-existe"),false,false,"");
         expectCore(!missing["ok"].toBool()&&missing["written"].toList().isEmpty(),"export refuses missing folder");}
        std::cout<<"TEXT_PLAYLIST_IMPORT_PASS native parsing, local-first, cloud transactions and interruption recovery\n";return 0;
    }catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
