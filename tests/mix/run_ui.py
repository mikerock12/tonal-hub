import os,shutil,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2];OUT=ROOT/'out/mix-ui';OUT.mkdir(parents=True,exist_ok=True)
# Renderer double for UI wiring only. The geometry and JNI are tested separately.
fest=OUT/'TonalLiving'
fest.mkdir(exist_ok=True)
(fest/'qmldir').write_text('module TonalLiving\nViradaCanvas 1.0 ViradaCanvas.qml\n')
(fest/'ViradaCanvas.qml').write_text("""import QtQuick
Item {
  property int currentMs: -10000
  property bool christmas: false
  property int volume: 0
  function previewMs(){return currentMs}
  function present(ms,year,particles,level,natal){christmas=natal;volume=level}
  function clear(){volume=0}
}""")
module=OUT/'MixHarness';module.mkdir(exist_ok=True)
(module/'qmldir').write_text('module MixHarness\nsingleton App 1.0 App.qml\nsingleton Theme 1.0 Theme.qml\nsingleton Icons 1.0 Icons.qml\nsingleton Nav 1.0 Nav.qml\nsingleton Playlists 1.0 Playlists.qml\n')
for n in ['Theme','Icons']:shutil.copyfile(ROOT/f'qml/{n}.qml',module/f'{n}.qml')
(module/'Nav.qml').write_text('pragma Singleton\nimport QtQuick\nQtObject{property string rightPanel:"";property bool canBack:false;property bool canForward:false;property var current:({page:"home"});function back(){}function forward(){}property var me:({id:"user"});function toast(t){}function go(a,b){}function likedSongsUri(){return ""}}')
(module/'Playlists.qml').write_text('pragma Singleton\nimport QtQuick\nQtObject{property var editable:[];function createWithTracks(a){}}')
themes_json=(ROOT/'resources/themes.json').read_text(encoding='utf-8')
(module/'App.qml').write_text('''pragma Singleton
import QtQuick
QtObject {
 property QtObject librespot:QtObject{property int state:1;property string statusText:"Test engine";property int bitrate:320;function restart(){}function login(){}}
 property string version:"test"
 property QtObject theme:QtObject{property string themeId:"tonal";property var themes:('''+themes_json+''').themes;property var current:themes.filter(t=>t.id===themeId)[0]}
 function dominantColor(url,callback){callback("#344455")}
 function cleanPlaylistDetails(name,description){const line=t=>String(t).replace(/<[^>]*>/g,"").replace(/&amp;/g,"&").split(" ").filter(w=>w!=="").join(" ");return {name:line(name),description:line(description),display:line(description)}}
 property QtObject auth:QtObject{property bool authenticated:true;property string userId:"user"}
 property QtObject music:QtObject{property var homeAlbums:[];property var favoriteRows:[];function requestHomeAlbums(){}signal changed();function summary(k,v){return {ms:0,plays:0,tracks:[]}}function liked(t){return favoriteRows.indexOf(t.uri)>=0}function favorite(t){let i=favoriteRows.indexOf(t.uri);if(i>=0)favoriteRows.splice(i,1);else favoriteRows.push(t.uri);changed()}}
 property QtObject player:QtObject{property bool transitionsEnabled:false;property string transitionEffect:"random";property int transitionSeconds:6;property int transitionIntroSeconds:6;property bool transitionsAvailable:true;property string transitionStatus:"";property var transitionEffects:[{id:"random",name:"Aleatório",description:"Um efeito diferente a cada troca."},{id:"fade",name:"Fade cruzado",description:"d"},{id:"echo",name:"Eco de despedida",description:"d"},{id:"filter",name:"Troca de graves",description:"d"},{id:"brake",name:"Freio de vinil",description:"d"},{id:"reverb",name:"Banho de reverb",description:"d"},{id:"roll",name:"Loop acelerado",description:"d"},{id:"orbit",name:"Órbita estéreo",description:"d"},{id:"reverse",name:"Fita ao contrário",description:"d"},{id:"radio",name:"Rádio de bolso",description:"d"},{id:"pulse",name:"Pulso crescente",description:"d"},{id:"flanger",name:"Jato de guitarra",description:"d"}];property int volume:60;property string coverUrlLarge:"";function setVolume(v){volume=Math.max(0,Math.min(100,v))}property int volumeBeforeMute:30;function toggleMute(){if(volume>0){volumeBeforeMute=volume;setVolume(0)}else setVolume(volumeBeforeMute)}property string contextUri:"";property string trackUri:"";property bool hasTrack:false;property string repeatMode:"off";property int repeatCycles:0;function cycleRepeat(){repeatCycles++;repeatMode=repeatMode==="off"?"context":repeatMode==="context"?"track":"off"}property bool isPlaying:false;property bool shuffle:false;property var queue:[{uri:"spotify:track:next",name:"Next song",artists:"Next artist",durationMs:180000}];property bool delayQueue:false;property int refreshes:0;signal queueRefreshFinished(int status);function refreshQueue(){refreshes++;if(!delayQueue){queueChanged();queueRefreshFinished(200)}}signal playbackRequested();function togglePlay(){}function playContext(a,b,c){}function playUris(a,b){}property var playlistInsertions:[];function insertTracksInQueue(rows,placement){playlistInsertions=playlistInsertions.concat([{rows:rows,placement:placement,sourceTotal:rows.length}])}function insertTracksInQueueFrom(rows,placement,sourceTotal){playlistInsertions=playlistInsertions.concat([{rows:rows,placement:placement,sourceTotal:sourceTotal}])}function queueMaxEntries(){return 500}}
 property QtObject listeningMix:QtObject{property bool busy:false;property string status:"";property var received:({});property var previewQueue:[];property var committedRows:[];property bool discoveryEnabled:false;property bool randomEnabled:false;property bool enrichmentEnabled:false;property string enrichmentStatus:"";function queueFor(uri){return committedRows}property var applied:null;function applyModes(rows,shake,random,discovery){applied={rows:rows,shake:shake,random:random,discovery:discovery}}property int appliedPosition:-1;signal changed();signal previewReady();function preview(rows,index,random,discovery,album){received={rows:rows,index:index,random:random,discover:discovery,album:album};previewQueue=rows.slice();previewReady();changed()}function applyPreview(position){appliedPosition=position}function cancel(){}function order(n,seed){let a=[];for(let i=1;i<n;i++)a.push(i);a.push(0);return a}function play(rows,index,random,discover,album){received={rows:rows,index:index,random:random,discover:discover,album:album}}}
 property QtObject catalogStats:QtObject{
  property int revision:0
  property var known:({"spotify:track:fixture0":1200,"spotify:track:fixture1":4831164,"spotify:track:fixture2":200500,"spotify:track:fixture3":-1,"spotify:track:q1":10,"spotify:track:q2":2200,"spotify:track:q3":27396836,"spotify:track:q5":999})
  property var requested:[]
  signal playsChanged()
  signal artistStatsReady(string id,var stats)
  function plays(uri){return known[uri]!==undefined?known[uri]:-1}
  function requestAlbums(ids){requested=requested.concat(ids)}
  function albumKnown(id){return true}
  function pendingAlbums(){return 0}
  function artistStats(id){}
  function compact(v){if(v<0)return "";if(v<1000)return String(v);const u=["K","M","B"];let x=v,i=-1;while(x>=1000&&i<2){x/=1000;i++}const r=Math.round(x*10)/10;return (r===Math.floor(r)?String(r):r.toFixed(1).replace(".",","))+u[i]}
 }
 property QtObject api:QtObject{
  property int writes:0
  property int collectionStatus:200
  property int catalogStatus:200
  property int catalogReads:0
  property bool rateLimited:false
  property string rateLimitMessage:""
  property string catalogNext:""
  property var catalogPending:[]
  property bool catalogDeferred:false
  function catalogReply(callback, group){if(catalogStatus!==200){callback(catalogStatus,{error:{message:"Aguarde 7200 s"},retry_after:7200});return}callback(200,{items:[{id:group,uri:"spotify:album:"+group,name:"Synthetic "+group,album_type:group,release_date:"2026",images:[]}],next:catalogNext||null})}
  property int pagedReads:0
  function call(method,path,query,body,callback){if((path.indexOf("/albums/")===0||path.indexOf("/playlists/")===0)&&collectionStatus!==200){callback(collectionStatus,{error:{message:"O Spotify limitou esta consulta. Aguarde 7200 s para tentar novamente."},retry_after:7200});return}if(path.indexOf("/artists/")>=0&&path.indexOf("/albums")>0){catalogReads++;if(catalogDeferred)catalogPending=catalogPending.concat([{callback:callback,group:query.include_groups}]);else catalogReply(callback,query.include_groups||"album");return}if(path.indexOf("/artists/")===0){callback(200,{name:"Fixture Band",uri:"spotify:artist:test",images:[],genres:[]});return}if(path==="/search"&&query.type==="track"){callback(200,{tracks:{items:[]}});return}if(path.indexOf("/paged/")===0){const n=parseInt(path.substring(7));const its=[];for(let i=0;i<100;i++)its.push({uri:"spotify:track:p"+n+"_"+i,name:(n===6&&i===99?"AAA última página":"Z página "+n+" "+i),duration_ms:1000,artists:[{id:"a",name:"Banda"}],album:{id:"al",name:"Album",images:[]}});pagedReads++;callback(200,{items:its,next:n<6?"/paged/"+(n+1):null});return}if(method!=="GET")writes++;let items=[];for(let i=0;i<6;i++)items.push({uri:"spotify:track:fixture"+i,id:"fixture"+i,name:"Fixture song "+i,duration_ms:180000,artists:[{id:"artist",name:"Test Band"}],album:{id:"album",name:"Test Album",images:[]}});if(path.indexOf("/albums/")===0&&path.indexOf("/tracks")>0){callback(200,{items:items,next:null,total:12});return}if(path.indexOf("/playlists/")===0){callback(200,{name:"Fixture Playlist",uri:"spotify:playlist:list",images:[],owner:{id:"user",display_name:"Synthetic owner"},items:{items:items.map(t=>({item:t})),total:6,next:null}});return}if(path.indexOf("/albums/")===0)callback(200,{id:"album",uri:"spotify:album:album",name:"Test Album",release_date:"1994-01-01",artists:[{id:"artist",name:"Test Band"}],images:[],total_tracks:6,tracks:{items:items,next:null}});else callback(200,{items:[],next:null});}
 }
}
''',encoding='utf-8')
shutil.copy2(ROOT/'qml/companion/ChristmasGarlandData.js',OUT/'ChristmasGarlandData.js')
(OUT/'RightPanel.qml').write_text('import MixHarness 1.0'+chr(10)+(ROOT/'qml/panels/RightPanel.qml').read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal'),encoding='utf-8')
for folder in ['qml/components','qml/companion']:
 for p in (ROOT/folder).glob('*.qml'):
  text=p.read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal').replace('qrc:/themes/resources/theme-icons/',(ROOT/'resources/theme-icons').as_uri()+'/').replace('qrc:/companion/resources/living/',(ROOT/'resources/living').as_uri()+'/').replace('qrc:/companion/resources/seasonal/',(ROOT/'resources/seasonal').as_uri()+'/');text=text.replace('import QtQuick','import MixHarness 1.0\nimport QtQuick',1);(OUT/p.name).write_text(text,encoding='utf-8')
for p in (ROOT/'qml/companion').glob('*.js'):shutil.copyfile(p,OUT/p.name)
(OUT/'DevicePopup.qml').write_text('import MixHarness 1.0'+chr(10)+(ROOT/'qml/panels/DevicePopup.qml').read_text(encoding='utf-8'),encoding='utf-8')
top=(ROOT/'qml/panels/TopBar.qml').read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal')
for key,value in {'Ready':'1','Starting':'2','NeedsLogin':'3','NotFound':'4','Crashed':'5'}.items():top=top.replace('Librespot.'+key,value)
(OUT/'TopBar.qml').write_text('import MixHarness 1.0\n'+top,encoding='utf-8')
bar=(ROOT/'qml/panels/PlayerBar.qml').read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal');(OUT/'PlayerBar.qml').write_text('import MixHarness 1.0'+chr(10)+bar,encoding='utf-8')
text=(ROOT/'qml/pages/CollectionPage.qml').read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal');(OUT/'CollectionPage.qml').write_text('import MixHarness 1.0\n'+text,encoding='utf-8')
(OUT/'ArtistPage.qml').write_text('import MixHarness 1.0\n'+(ROOT/'qml/pages/ArtistPage.qml').read_text(encoding='utf-8').replace('import "qrc:/companion/qml/companion" as Personal','import "." as Personal'),encoding='utf-8')
(OUT/'PlaylistExportDialog.qml').write_text('import MixHarness 1.0\n'+(ROOT/'qml/pages/PlaylistExportDialog.qml').read_text(encoding='utf-8'),encoding='utf-8')
(OUT/'HomePage.qml').write_text('import MixHarness 1.0\n'+(ROOT/'qml/pages/HomePage.qml').read_text(encoding='utf-8'),encoding='utf-8')
(OUT/'tst_mix.qml').write_text('''import QtQuick
import QtQuick.Controls
import QtTest
import MixHarness 1.0
Pane {id:harness;width:1000;height:800;padding:0;palette.button:"#263440";palette.buttonText:"#f5f5f5";background:Rectangle{color:"#121212"}
 Component {
  id:queueFixture
  Rectangle {
   width:640;height:485;x:20;y:20;z:110
   color:App.theme.current.panel
  QueueEditor {
   objectName:"fixtureQueueEditor"
   anchors.fill:parent
   anchors.margins:10
   tone:App.theme.current
   catalog:App.catalogStats
   search:QtObject {
    property string originStatus:""
    property var rows:[]
    signal changed()
    function setEntries(r,fetch){rows=r;changed()}
    function search(q,limit){const k=q.trim().toLowerCase();const out=[];rows.forEach((r,i)=>{if((r.title+" "+r.artists+" "+r.album).toLowerCase().indexOf(k)>=0)out.push({index:i,fields:2,detail:i===2?"Tóquio · Japão":""})});return out.slice(0,limit)}
   }
   player:QtObject {
    property bool hasTrack:true
    property string trackName:"Entre Estações"
    property string artistsText:"Vento Norte"
    property string coverUrl:""
    property string queueEditToken:"1"
    property int playedEntry:-1
    function playQueueEntry(token,index){if(token===queueEditToken)playedEntry=index}
    property var queue:[
     {name:"Luz de Vidro",artists:"Vento Norte",albumId:"a",durationMs:180000,uri:"spotify:track:q1"},
     {name:"Maré Baixa",artists:"Vento Norte",albumId:"a",durationMs:240000,uri:"spotify:track:q2"},
     {name:"Órbita",artists:"Sete Luas",albumId:"b",durationMs:180000,mixExternal:true,uri:"spotify:track:q3"},
     {name:"A Última Rua",artists:"Sete Luas",albumId:"b",durationMs:120000,uri:"spotify:track:q4"},
     {name:"Farol",artists:"Horizonte Sul",albumId:"c",durationMs:240000,uri:"spotify:track:q5"}
    ]
    function editQueue(token,order){
     if(token!==queueEditToken)return false
     queueEditToken=String(Number(queueEditToken)+1)
     queue=order.map(i=>queue[i])
     return true
    }
   }
  }
  }
 }
 QtObject{id:personal;property QtObject driveSync:QtObject{property bool available:true;property bool connected:true;property bool busy:false;property string status:"Backup em dia: hoje";property string email:"pessoa@example.com";property int syncs:0;function syncNow(){syncs++}};property bool backupBusy:false;property int backupBytes:0;signal backupChanged();signal message(string text);function cancelBackup(){}property var current:({provider:"Spotify",id:"current",uri:"spotify:track:current",title:"Current song",artist:"Current artist",artistId:"AAAAAAAAAAAAAAAAAAAAAA",album:"Current album",albumId:"BBBBBBBBBBBBBBBBBBBBBB",durationMs:180000});property var favorites:[];property var playlists:[];property var lines:[];property bool busy:false;property string background:"Sem animação";property string photo:"";property var lyricStyle:({});property bool syncEnabled:true;property string lyricStatus:"";property int syncOffset:0;property bool historyEnabled:true;property int requestedDays:-1;property var storageInfo:({databaseBytes:2048,lastBackupBytes:1024});property QtObject stories:QtObject{property var state:({ready:false,busy:false,summary:"",modelBytes:0,cacheBytes:0,status:"Synthetic UI fixture"});function cancel(){}};property var statisticsReport:({rows:[],recommendations:[]});signal statisticsChanged();function requestStatistics(d,k){requestedDays=d;statisticsChanged()}function insights(d){return {themes:[],artists:[],albums:[],genres:[]}}signal lyricsChanged();signal changed();function refreshMetadata(){}function statistics(d,k){return {rows:[],recommendations:[]}}function lineAt(p){return -1}function fetchLyrics(){}function translate(a){}function summary(k,v){return {}}function playlistTracks(k){return []}function liked(t){return false}property var seeks:[];function seek(ms){seeks=seeks.concat([ms])}}
 TopBar{id:globalHeader;z:100;width:1000;height:72}
 SignalSpy{id:statsSpy;target:globalHeader;signalName:"statisticsRequested"}
 SignalSpy{id:backupSpy;target:globalHeader;signalName:"backupActionRequested"}
 BackupActions{id:backupActions;controller:personal}
 QtObject{id:jam;property bool busy:false;property string status:"Synthetic Jam fixture";property var session:({});property int reads:0;signal notice(string text);function refresh(){reads++}function start(){}function leave(){}function copyInvite(){}function join(value){}}
 JamDialog{id:jamDialog;controller:jam}
 JamToast{id:jamToast;controller:jam;width:380;z:1000}
 StoryCard{id:progressCard;controller:personal;width:700;visible:false}
 MusicPanel{id:personalPanel;controller:personal;audioEngine:null;mixController:App.listeningMix;transportPlayer:App.player;position:12345;themeTokens:Theme.palette}
 SignalSpy{id:lyricsTabSpy;target:personalPanel;signalName:"lyricsRequested"}
 SignalSpy{id:artistNavigationSpy;target:personalPanel;signalName:"artistRequested"}
 SignalSpy{id:albumNavigationSpy;target:personalPanel;signalName:"albumRequested"}
 QtObject{id:fakeLiving;property var settings:({profile:"balanced",particlesEnabled:true,particleDensity:1,themeDecorations:true,santaEnabled:true,musicReactiveLights:true,touchInteraction:true,coverScale:1,santaScale:0.28});property var quality:({running:true,effective:"balanced",targetFps:30,maxParticles:96,degradeReason:""});function setSetting(k,v){let s=Object.assign({},settings);s[k]=v;settings=s}function resetDefaults(){}}
 GraphicsSettingsDialog{id:graphicsDialog;living:fakeLiving}
 Item{id:behindProbe;anchors.fill:parent;z:9999;enabled:false;property int clicks:0;TapHandler{onTapped:behindProbe.clicks++}MouseArea{anchors.fill:parent;onClicked:behindProbe.clicks++}}
 SeekBar{id:themedSeek;x:20;y:760;width:300;value:0.5}
 ThemeDialog{id:themeDialog}
 QtObject{id:fakeLog;property string headline:"";property bool healthy:true;property bool loading:false;property var entries:[];property string notice:"";property int reads:0;property int copies:0
  function refresh(){reads++;headline="1 erro, 1 aviso.";healthy=false;entries=[{time:"30/12 10:00:02",level:"ERRO",area:"áudio",text:"Falha <b>de teste</b>",problem:true},{time:"30/12 10:00:01",level:"AVISO",area:"Spotify",text:"GET /v1/me respondeu HTTP 429",problem:true},{time:"30/12 10:00:00",level:"OK",area:"saúde",text:"Áudio contínuo",problem:false}]}
  function suggestedFile(){return "file:///log-dev.txt"}function save(u){}function copy(){copies++;notice="Log copiado."}function clear(){entries=[];healthy=true;headline="Tudo bem: nenhuma falha registrada."}}
 DevLogDialog{id:logDialog;log:fakeLog}
 PlayerBar{id:playerBar;x:0;y:700;z:10;width:1000;height:80}
 CollectionPage{id:page;anchors.fill:parent;route:({page:"album",params:{id:"album"}})}
 HomePage{id:home;visible:false;width:900;height:700}
 ArtistPage{id:artistPage;visible:false;width:900;height:700}
 TestCase{name:"CollectionMix";when:windowShown
  function captureSong(item,file){let done=false;item.grabToImage(function(image){image.saveToFile(file);done=true});tryVerify(function(){return done},3000)}
  function test_artist_discography_error_retry_and_lazy_categories(){
   App.api.catalogStatus=429;App.api.catalogReads=0;artistPage.visible=true;artistPage.route={page:"artist",params:{id:"fixture"}};wait(30);
   compare(App.api.catalogReads,1);compare(artistPage.releaseStatus.album,"error");verify(findChild(artistPage,"artistDiscography").visible);
   verify(findChild(artistPage,"discographyStatus").text.indexOf("7200")>=0);verify(findChild(artistPage,"discographyRetry").visible);
   App.api.catalogStatus=200;artistPage.loadReleaseGroup("album");compare(artistPage.releases.length,1);compare(artistPage.releaseStatus.album,"ready");
   artistPage.releaseFilter="single";compare(artistPage.releases.length,2);compare(artistPage.releaseStatus.single,"ready");
   artistPage.releaseFilter="compilation";compare(artistPage.releases.length,3);compare(artistPage.releases[2].type,"compilation");
   let calls=App.api.catalogReads;artistPage.releaseFilter="album";compare(App.api.catalogReads,calls);artistPage.visible=false;
  }
  function test_artist_discography_ignores_late_previous_artist(){
   App.api.catalogDeferred=true;App.api.catalogPending=[];artistPage.route={page:"artist",params:{id:"old"}};wait(30);
   let old=App.api.catalogPending[0];artistPage.route={page:"artist",params:{id:"new"}};wait(30);
   App.api.catalogReply(old.callback,"old");compare(artistPage.releases.length,0);
   App.api.catalogReply(App.api.catalogPending[1].callback,"album");compare(artistPage.releases.length,1);compare(artistPage.releases[0].id,"album");App.api.catalogDeferred=false;App.api.catalogPending=[];
  }
  function test_artist_discography_manual_paging_keeps_cards_and_failed_link(){
   App.api.catalogStatus=200;App.api.catalogReads=0;App.api.catalogNext="https://api.spotify.com/v1/artists/pages/albums?include_groups=album&offset=10&limit=10";
   artistPage.route={page:"artist",params:{id:"pages"}};wait(30);compare(App.api.catalogReads,1);compare(artistPage.releases.length,1);
   artistPage.showAllReleases=true;artistPage.loadMoreReleases();compare(App.api.catalogReads,2);compare(artistPage.releases.length,1);compare(artistPage.releaseStatus.album,"ready");
   App.api.catalogStatus=429;artistPage.loadMoreReleases();compare(artistPage.releaseStatus.album,"error");compare(artistPage.releaseNext.album,App.api.catalogNext);compare(artistPage.releases.length,1);
   App.api.catalogStatus=200;artistPage.loadMoreReleases();compare(artistPage.releaseStatus.album,"ready");compare(artistPage.releases.length,1);App.api.catalogNext="";
  }
  function test_jam_dialog_and_bounded_plain_text_notices(){
   let before=jam.reads;jamDialog.present();compare(jam.reads,before+1);verify(jamDialog.visible);jamDialog.close();
   jam.notice("<b>Synthetic participant</b> entrou no Jam");compare(jamToast.message,"<b>Synthetic participant</b> entrou no Jam");verify(jamToast.showing);
   for(let i=0;i<20;i++)jam.notice("Synthetic change "+i);verify(jamToast.pending.length<=8);
   jamToast.message="";jamToast.pending=[];jamToast.showing=false;
  }
  function test_rule_summary_has_no_model_controls(){
   const old=personal.stories.state;
   personal.stories.state={ready:true,busy:false,summary:"",items:[]};
   let button=findChild(progressCard,"readerAnalyzeButton"),summary=findChild(progressCard,"readerSummary");verify(button!==null&&summary!==null);compare(button.text,"Resumir repertório");verify(summary.text.indexOf("por regras")>=0);
   personal.stories.state={ready:true,busy:false,summary:"Neste período, os gêneros mais presentes são Grunge.",status:"Resumo local por regras",items:[{title:"Fixture",artist:"Synthetic",theme:"Grunge • intenso",meaning:"Contribui para o resumo."}]};
   compare(button.text,"Atualizar resumo");verify(summary.text.indexOf("Grunge")>=0);personal.stories.state=old;
  }
  function test_home_uses_local_album_evidence(){
   const first={kind:"album",id:"first",uri:"spotify:album:first",title:"Recently heard",listenedMs:1000,lastAt:2000};
   const favorite={kind:"album",id:"favorite",uri:"spotify:album:favorite",title:"Most heard",listenedMs:9000,lastAt:1000};
   App.music.homeAlbums=[first,favorite];compare(home.recent.length,2);compare(home.recent[0].title,"Recently heard");compare(home.favoriteAlbums[0].title,"Most heard");
   home.serviceAlbums=[first,{kind:"album",id:"saved",uri:"spotify:album:saved",title:"Saved album"}];compare(home.savedAlbums.length,3);
   App.music.homeAlbums=[];home.serviceAlbums=[];
  }
  function test_backup_only_in_main_menu(){
   let account=findChild(globalHeader,"accountMenu");verify(account!==null);let sub=null;
   for(let i=0;i<account.count;i++){let it=account.itemAt(i);if(it&&it.subMenu&&it.subMenu.objectName==="backupSubMenu")sub=it.subMenu}
   verify(sub!==null,"Backup submenu in the main menu");let names=[];for(let i=0;i<sub.count;i++)names.push(sub.itemAt(i).text);
   compare(names,["Fazer backup e sincronizar agora","Configurar backup no Google Drive…","Exportar backup para arquivo…","Restaurar backup de arquivo…"]);
   account.popup(globalHeader,600,60);tryVerify(()=>account.opened,1000);sub.popup(globalHeader,600,200);tryVerify(()=>sub.opened,1000);sub.currentIndex=2;wait(120);
   grabImage(harness.Window.window.contentItem).save("backup-main-menu.png");
   let before=backupSpy.count;sub.itemAt(2).triggered();compare(backupSpy.count,before+1);compare(backupSpy.signalArguments[backupSpy.count-1][0],"export");
   sub.close();account.close();verify(!personalPanel.opened,"backup must not open the Sua música panel")
  }
  function test_backup_actions_open_only_backup_windows(){
   let drive=personal.driveSync;let syncs=drive.syncs;backupActions.run("sync");compare(drive.syncs,syncs+1);
   let status=findChild(backupActions,"backupSyncStatus");tryVerify(()=>status.opened,1000);wait(80);grabImage(harness.Window.window.contentItem).save("backup-sync-status.png");status.close();
   backupActions.run("restore");let confirm=findChild(backupActions,"backupRestoreConfirm");tryVerify(()=>confirm.opened,1000);confirm.close();
   personal.backupBusy=true;personal.backupChanged();let progress=findChild(backupActions,"backupProgress");tryVerify(()=>progress.opened,1000);
   personal.backupBusy=false;personal.backupChanged();tryVerify(()=>!progress.opened,1000);
   backupActions.awaiting=true;personal.message("Backup completo salvo fora do aplicativo.");let result=findChild(backupActions,"backupResult");tryVerify(()=>result.opened,1000);
   compare(findChild(backupActions,"backupResultText").text,"Backup completo salvo fora do aplicativo.");verify(!backupActions.awaiting);result.close();
   personal.message("Outra mensagem do painel");wait(50);verify(!result.opened,"unrelated messages do not open the backup result");
   verify(!personalPanel.opened,"backup windows open without the Sua música panel")
  }
  function test_global_statistics_backup_and_all_time_period(){
   let stats=findChild(globalHeader,"globalStatistics"),backup=findChild(globalHeader,"globalBackup");verify(stats!==null&&stats.visible);compare(backup,null,"no separate backup icon in the header");let before=statsSpy.count;mouseClick(stats);compare(statsSpy.count,before+1);
   personalPanel.section=1;personalPanel.open();let period=findChild(personalPanel,"statisticsPeriod");compare(period.count,6);period.currentIndex=5;period.activated(5);compare(personal.requestedDays,0);personalPanel.showSong();verify(stats.visible);let point=stats.mapToItem(globalHeader,0,0);verify(point.x>=0&&point.x+stats.width<=globalHeader.width);personalPanel.close();period.currentIndex=0;
  }
  function test_song_pages_fill_viewport_and_snap(){
   personalPanel.showSong();let pages=findChild(personalPanel,"songPages");verify(pages!==null);compare(pages.count,3);pages.currentIndex=0;wait(300);
   compare(Math.round(pages.contentY),0);for(let i=0;i<3;i++)compare(Math.round(pages.model.get(i).height),Math.round(pages.height));
   mouseWheel(pages,pages.width/2,pages.height/2,0,-600);wait(800);compare(pages.currentIndex,1);compare(Math.round(pages.contentY),Math.round(pages.height));
   captureSong(findChild(personalPanel,"songPanelBody"),"song-page-lyrics-0140.png");
   pages.currentIndex=2;wait(300);compare(Math.round(pages.contentY),Math.round(2*pages.height));
   pages.currentIndex=0;wait(300);console.log("SONG_GEOMETRY",personalPanel.height,personalPanel.contentItem.height,pages.height,pages.model.get(0).height,findChild(personalPanel,"songControls").y,findChild(personalPanel,"songControls").height);captureSong(findChild(personalPanel,"songPanelBody"),"song-page-music-0140.png");personalPanel.close();
  }
  function test_song_artist_and_album_links_use_real_ids(){
   personalPanel.showSong();let artist=findChild(personalPanel,"songArtistLink"),album=findChild(personalPanel,"songAlbumLink");verify(artist!==null&&album!==null);verify(artist.navigable&&album.navigable);
   let artistsBefore=artistNavigationSpy.count,albumsBefore=albumNavigationSpy.count;mouseClick(artist);compare(artistNavigationSpy.count,artistsBefore+1);compare(artistNavigationSpy.signalArguments[artistNavigationSpy.count-1][0],"AAAAAAAAAAAAAAAAAAAAAA");
   mouseClick(album);compare(albumNavigationSpy.count,albumsBefore+1);compare(albumNavigationSpy.signalArguments[albumNavigationSpy.count-1][0],"BBBBBBBBBBBBBBBBBBBBBB");personalPanel.close();
  }
  function test_share_freezes_identity_and_validates_link(){
   personalPanel.showSong();let share=findChild(personalPanel,"songShareDialog");verify(share!==null);
   share.present({uri:"spotify:track:0123456789ABCDEFGHIJKL",title:"Música de teste · dados sintéticos",artist:"Artista de teste"});
   compare(share.link,"https://open.spotify.com/track/0123456789ABCDEFGHIJKL");let old=personal.current;personal.current=Object.assign({},old,{title:"Outra música"});compare(share.track.title,"Música de teste · dados sintéticos");
   for(let i=0;i<3;i++){share.style=i;wait(120);captureSong(findChild(share,"sharePreview"),"share-style-"+i+"-0140.png")}
   share.track={uri:"spotify:artist:0123456789ABCDEFGHIJKL"};compare(share.link,"");share.close();personal.current=old;personalPanel.close();
  }
  function test_discovery_waits_for_fresh_queue(){
   personalPanel.songQueueSource=[];personalPanel.queueAnchor="";App.player.queue=[];App.player.delayQueue=true;App.listeningMix.previewQueue=[];
   personalPanel.showSong();personalPanel.discoveryPlayback=true;let before=App.player.refreshes;personalPanel.remixSong(false);
   compare(App.player.refreshes,before+1);compare(App.listeningMix.previewQueue.length,0);
   App.player.queue=[{uri:"spotify:track:next",name:"Next song",artists:"Next artist",artistId:"artist123",albumId:"album123",album:"Next Album",year:1994,durationMs:180000}];App.player.queueRefreshFinished(200);
   compare(App.listeningMix.previewQueue.length,2);compare(App.listeningMix.previewQueue[1].artistId,"artist123");compare(App.listeningMix.previewQueue[1].year,1994);
   findChild(personalPanel,"songQueueDialog").close();personalPanel.close();App.player.delayQueue=false;personalPanel.discoveryPlayback=false;
  }
  function test_metadata_refresh_keeps_queue_request(){
   personalPanel.songQueueSource=[];personalPanel.queueEdited=false;App.player.delayQueue=true;App.listeningMix.previewQueue=[];
   personalPanel.showSong();personalPanel.remixSong(false);verify(personalPanel.queueLoading);
   let original=personal.current;personal.current=Object.assign({},original,{album:"Refreshed metadata"});
   verify(personalPanel.queueLoading);App.player.queueRefreshFinished(200);compare(App.listeningMix.previewQueue.length,2);
   findChild(personalPanel,"songQueueDialog").close();personalPanel.close();personal.current=original;App.player.delayQueue=false;
  }
  function test_queue_failure_finishes_without_applying(){
   personalPanel.songQueueSource=[];personalPanel.queueEdited=false;App.player.delayQueue=true;App.listeningMix.previewQueue=[];
   personalPanel.showSong();personalPanel.remixSong(false);verify(personalPanel.queueLoading);
   App.player.queueRefreshFinished(403);verify(!personalPanel.queueLoading);verify(!personalPanel.queueEdited);verify(personalPanel.queueNotice.indexOf("403")>=0);compare(App.listeningMix.previewQueue.length,0);
   findChild(personalPanel,"songQueueDialog").close();personalPanel.close();App.player.delayQueue=false;
  }
  function test_modes_preserve_committed_discoveries(){
   let mix=App.listeningMix;mix.committedRows=[personal.current,{uri:"spotify:track:source-next",title:"Source next"},{uri:"spotify:track:outside",title:"Accepted discovery",mixExternal:true}];mix.discoveryEnabled=true;
   personalPanel.showSong();tryCompare(personalPanel,"visible",true);personalPanel.openQueue();compare(personalPanel.queuedRows.length,3);verify(personalPanel.discoveryPlayback);
   personalPanel.changeSongMode(0);verify(mix.received.discover);compare(mix.received.rows.filter(t=>t.mixExternal).length,1);
   personalPanel.changeSongMode(1);verify(mix.received.discover);verify(mix.received.random);compare(mix.received.rows.filter(t=>t.mixExternal).length,1);
   personalPanel.changeSongMode(2);verify(!mix.received.discover);verify(mix.received.random);
   // Closing without Apply must restart the next edit from the committed queue.
   let dialog=findChild(personalPanel,"songQueueDialog");dialog.close();tryCompare(dialog,"visible",false);personalPanel.queuedRows=[personal.current];
   personalPanel.changeSongMode(0);verify(mix.received.discover);compare(mix.received.rows.filter(t=>t.mixExternal).length,1);
   findChild(personalPanel,"songQueueDialog").close();personalPanel.close();mix.committedRows=[];mix.discoveryEnabled=false;mix.randomEnabled=false;personalPanel.discoveryPlayback=false;personalPanel.randomPlayback=false;
  }
  function test_queue_500_entries_capture(){
   const card=queueFixture.createObject(harness)
   const editor=findChild(card,"fixtureQueueEditor")
   const tracks=Array.from({length:499},(_,i)=>({name:"Faixa de teste "+String(i+2).padStart(3,"0"),artists:"Dados sintéticos",albumId:"fixture",durationMs:180000}))
   editor.player.trackName="Playlist de teste · faixa 001"
   editor.player.queue=tracks
   editor.reload()
   const list=findChild(editor,"editableQueueList")
   tryCompare(list,"count",499)
   verify(findChild(editor,"queueSummary").text.startsWith("500 mús."))
   list.positionViewAtEnd()
   tryVerify(()=>list.itemAtIndex(498)!==null)
   compare(list.itemAtIndex(498).name,"Faixa de teste 500")
   captureSong(card,"desktop-fila-500-0161.png")
   card.destroy()
  }
  function test_queue_editor_summary_move_and_clear(){
   const card=queueFixture.createObject(harness)
   const editor=findChild(card,"fixtureQueueEditor")
   const summary=findChild(editor,"queueSummary")
   compare(summary.text,"6 mús. · 3 álb. · 3 art. · 16min 0s")
   const list=findChild(editor,"editableQueueList")
   tryCompare(list,"count",5)
   tryVerify(()=>list.itemAtIndex(0)!==null)
   const labels=findChild(list.itemAtIndex(0),"queueTrackLabels")
   mouseDoubleClickSequence(labels,labels.width/2,labels.height/2)
   compare(editor.player.playedEntry,0)
   captureSong(card,"desktop-fila-01514.png")
   editor.editing=true
   editor.toggleMarked(1)
   editor.toggleMarked(2)
   editor.moveMarked(-1)
   compare(editor.player.queue.map(t=>t.name).join("|"),"Maré Baixa|Órbita|Luz de Vidro|A Última Rua|Farol")
   compare(editor.markedCount,2)
   wait(200)
   captureSong(card,"desktop-editar-fila-01514.png")
   card.width=300
   const actions=findChild(editor,"queueBatchActions")
   tryVerify(()=>actions.children[2].x+actions.children[2].width<=editor.width)
   card.width=640
   editor.moveMarked(1)
   compare(editor.player.queue[0].name,"Luz de Vidro")
   editor.removeMarked()
   compare(editor.player.queue.map(t=>t.name).join("|"),"Luz de Vidro|A Última Rua|Farol")
   wait(160)
   const handle=findChild(list.itemAtIndex(0),"queueDragHandle")
   const start=handle.mapToItem(list,handle.width/2,handle.height/2)
   mousePress(list,start.x,start.y)
   mouseMove(list,start.x,start.y+editor.rowHeight)
   mouseMove(list,start.x,start.y+editor.rowHeight*2)
   mouseRelease(list,start.x,start.y+editor.rowHeight*2)
   compare(editor.player.queue.map(t=>t.name).join("|"),"A Última Rua|Farol|Luz de Vidro")
   verify(editor.player.editQueue(editor.loadedToken,[]))
   compare(summary.text,"1 mús. · 0 álb. · 0 art. · 0min 0s")
   card.destroy()
  }
  function test_dev_log(){
   const account=findChild(globalHeader,"accountMenu");let item=null;for(let n=0;n<account.count;++n)if(account.itemAt(n)&&account.itemAt(n).objectName==="devLogMenuItem")item=account.itemAt(n)
   verify(item!==null&&item.text.indexOf("Logs dev")===0)
   logDialog.open();tryCompare(logDialog,"opened",true);compare(fakeLog.reads,1)
   const body=logDialog.contentItem;const list=findChild(body,"devLogList")
   compare(list.count,3);compare(findChild(body,"devLogHeadline").text,"1 erro, 1 aviso.")
   wait(100);grabImage(logDialog.background.Window.window.contentItem).save("dev-log-0290.png")
   mouseClick(findChild(body,"devLogProblems"));compare(list.count,2)
   mouseClick(findChild(logDialog.footer,"copyDevLog"));compare(fakeLog.copies,1);compare(findChild(body,"devLogNotice").text,"Log copiado.")
   mouseClick(findChild(logDialog.footer,"clearDevLog"));compare(list.count,0);compare(findChild(body,"devLogHeadline").text,"Tudo bem: nenhuma falha registrada.")
   mouseClick(findChild(logDialog.footer,"closeDevLog"));tryCompare(logDialog,"visible",false)
  }
  function test_graphics_celebrations(){
   graphicsDialog.open();tryCompare(graphicsDialog,"opened",true)
   const prev=App.theme.themeId
   for (const natal of [false,true]) {
    const b=findChild(graphicsDialog.contentItem,natal ? "testChristmas":"testNewYear")
    verify(b!==null);compare(b.text,natal ? "teste do Natal":"teste da virada")
    graphicsDialog.musicVolume=48
    mouseClick(b)
    const popup=graphicsDialog.testPopup
    tryCompare(popup,"opened",true)
    const stage=findChild(popup.contentItem,"viradaBadge")
    verify(stage!==null);tryVerify(()=>!!stage.canvas)
    compare(stage.canvas.christmas,natal)
    compare(stage.canvas.volume,48)
    graphicsDialog.musicVolume=0;tryCompare(stage.canvas,"volume",0)
    if(natal){
     compare(stage.elapsed(new Date(2026,11,24,23,59,50)),-10000)
     compare(stage.elapsed(new Date(2026,11,25,0,0,0)),0)
     compare(stage.elapsed(new Date(2026,11,25,0,0,15)),-10001)
     compare(stage.elapsed(new Date(2027,0,1,0,0,0)),-10001)
     stage.canvas.currentMs=15000
    } else mouseClick(findChild(popup.contentItem,"endCelebration"))
    tryCompare(popup,"visible",false);tryCompare(stage,"canvas",null)
    compare(App.theme.themeId,prev)
   }
   graphicsDialog.close();tryCompare(graphicsDialog,"visible",false)
  }
  function test_graphics_settings_aligned_and_rounded(){
   graphicsDialog.open();tryCompare(graphicsDialog,"opened",true);wait(150);
   const body=graphicsDialog.contentItem;const ids=["auto","ultra","balanced","eco","static"];let top=-1;
   for(const id of ids){const chip=findChild(body,"profile_"+id);verify(chip!==null,id);const p=chip.mapToItem(body,0,0);
    verify(p.x>=0&&p.x+chip.width<=body.width-10,"chip "+id+" stays inside the dialog: "+p.x+"+"+chip.width+" of "+body.width);
    compare(chip.background.radius,chip.height/2);if(top<0)top=p.y;else compare(p.y,top,"chips share one row")}
   verify(findChild(body,"profile_balanced").selected);mouseClick(findChild(body,"profile_eco"));compare(fakeLiving.settings.profile,"eco");
   for(const name of ["graphicsReset","graphicsClose"]){const b=findChild(graphicsDialog.footer,name);verify(b!==null,name);compare(b.background.radius,b.height/2);
    const p=b.mapToItem(graphicsDialog.background,0,0);verify(p.x+b.width<=graphicsDialog.background.width-17,name+" keeps the right margin")}
   wait(250);grabImage(graphicsDialog.background.Window.window.contentItem).save("graphics-settings-0232.png");
   fakeLiving.setSetting("profile","balanced");graphicsDialog.close();tryCompare(graphicsDialog,"visible",false)
  }
  function test_lyrics_tab_close_and_click_guard(){
   personalPanel.externalLyrics=true;personalPanel.section=0;personalPanel.open();tryCompare(personalPanel,"opened",true);
   let close=findChild(personalPanel,"musicPanelClose");verify(close!==null&&close.visible,"close button in the library tab");
   lyricsTabSpy.clear();personalPanel.openLyricsTab();compare(lyricsTabSpy.count,1);tryCompare(personalPanel,"visible",false);
   personalPanel.externalLyrics=false;personalPanel.showSong();tryCompare(personalPanel,"opened",true);
   verify(findChild(personalPanel,"musicPanelClose").visible,"close button in the song tab");verify(findChild(personalPanel,"songHomeButton").visible);
   let pages=findChild(personalPanel,"songPages");pages.currentIndex=0;wait(300);
   behindProbe.clicks=0;behindProbe.enabled=true;let art=findChild(personalPanel,"songArt");
   mouseClick(art,art.width/2,art.height/2);mouseClick(art,art.width/2,art.height*0.2);
   let body=findChild(personalPanel,"songPanelBody");mouseClick(body,4,body.height-4);
   compare(behindProbe.clicks,0,"clicks on the player must not reach the page behind it");behindProbe.enabled=false;
   mouseClick(findChild(personalPanel,"musicPanelClose"));tryCompare(personalPanel,"visible",false);
  }
  function test_song_queue_preview(){personalPanel.showSong();tryCompare(personalPanel,"visible",true);let button=findChild(personalPanel,"songQueueButton");verify(button!==null);verify(button.visible);personalPanel.openQueue();compare(personalPanel.queuedRows.length,2);compare(personalPanel.queuedRows[0].title,"Current song");let dialog=findChild(personalPanel,"songQueueDialog");verify(dialog.visible);personalPanel.remixSong(true);compare(App.listeningMix.previewQueue.length,2);compare(App.listeningMix.appliedPosition,-1);App.listeningMix.applyPreview(personalPanel.position);compare(App.listeningMix.appliedPosition,12345);grabImage(dialog.contentItem).save("song-queue.png");dialog.close();personalPanel.close()}
  function test_track_switch_cancels_queue_request(){
   personalPanel.songQueueSource=[];personalPanel.queueEdited=false;App.player.delayQueue=true;App.listeningMix.previewQueue=[];
   personalPanel.showSong();personalPanel.remixSong(false);verify(personalPanel.queueLoading);
   let original=personal.current;personal.current=Object.assign({},original,{uri:"spotify:track:different"});
   verify(!personalPanel.queueLoading);verify(personalPanel.queueNotice.indexOf("mudou")>=0);App.player.queueRefreshFinished(200);compare(App.listeningMix.previewQueue.length,0);
   findChild(personalPanel,"songQueueDialog").close();personalPanel.close();personal.current=original;App.player.delayQueue=false;
  }
  function test_queue_sort_menu_plays_and_restore(){
   const card=queueFixture.createObject(harness)
   const editor=findChild(card,"fixtureQueueEditor")
   const list=findChild(editor,"editableQueueList")
   tryCompare(list,"count",5)
   tryVerify(()=>list.itemAtIndex(2)!==null)
   compare(list.itemAtIndex(2).byline,"Sete Luas · Descoberta · 27,4M plays")
   compare(list.itemAtIndex(3).byline,"Sete Luas")
   const button=findChild(editor,"queueSort")
   verify(button.enabled)
   compare(button.text,"↑↓ Ordenar")
   editor.chooseSort("plays")
   compare(editor.player.queue.map(t=>t.name).join("|"),"Órbita|Maré Baixa|Farol|Luz de Vidro|A Última Rua")
   compare(button.text,"↑↓ Mais tocadas (Spotify) ↓")
   verify(editor.sortStatus.indexOf("sem dado público no fim")>0)
   editor.chooseSort("plays")
   compare(editor.player.queue.map(t=>t.name).join("|"),"Luz de Vidro|Farol|Maré Baixa|Órbita|A Última Rua")
   editor.chooseSort("title")
   compare(editor.player.queue.map(t=>t.name).join("|"),"A Última Rua|Farol|Luz de Vidro|Maré Baixa|Órbita")
   editor.chooseSort("original")
   compare(editor.player.queue.map(t=>t.name).join("|"),"Luz de Vidro|Maré Baixa|Órbita|A Última Rua|Farol")
   wait(80);captureSong(card,"desktop-fila-ordenar-0181.png")
   card.destroy()
  }
  function test_queue_position_sort(){
   const card=queueFixture.createObject(harness)
   const editor=findChild(card,"fixtureQueueEditor")
   const before=editor.rows().map(r=>r.queueName)
   verify(before.length>=3)
   // 0.22.1: sem ordenação anterior, a primeira escolha vai do fim ao 1; a segunda volta.
   editor.chooseSort("position")
   compare(editor.rows().map(r=>r.queueName).join("|"),before.slice().reverse().join("|"))
   compare(editor.sortLabel(editor.sortMode,editor.sortDescending),"Posição fim → 1")
   editor.chooseSort("position")
   compare(editor.rows().map(r=>r.queueName).join("|"),before.join("|"))
   card.destroy()
  }
  function test_queue_search_play_and_keep_only(){
   const card=queueFixture.createObject(harness)
   const editor=findChild(card,"fixtureQueueEditor")
   const field=findChild(editor,"queueSearchField")
   verify(field.visible)
   field.text="sete luas"
   compare(editor.results.length,2)
   const results=findChild(editor,"queueSearchResults")
   verify(results.visible)
   verify(!findChild(editor,"editableQueueList").visible)
   tryCompare(results,"count",2)
   tryVerify(()=>results.itemAtIndex(1)!==null)
   compare(results.itemAtIndex(0).name,"Órbita")
   verify(results.itemAtIndex(0).note.indexOf("Japão")>=0)
   verify(findChild(editor,"queueSearchStatus").text.indexOf("2 de 5")===0)
   wait(80);captureSong(card,"desktop-fila-pesquisa-0220.png")
   mouseClick(findChild(results.itemAtIndex(1),"queueResultPlay"))
   compare(editor.player.playedEntry,3)
   const only=findChild(editor,"queueOnlySearch")
   verify(only.visible&&only.enabled)
   mouseClick(only)
   compare(editor.player.queue.map(t=>t.name).join("|"),"Órbita|A Última Rua")
   verify(editor.onlyApplied)
   verify(!only.enabled)
   field.text="nada disso"
   compare(editor.results.length,0)
   verify(!editor.onlyApplied)
   field.text=""
   verify(!editor.searching)
   verify(findChild(editor,"editableQueueList").visible)
   card.destroy()
  }
  function test_collection_sort_button_and_compact_plays(){
   tryCompare(page,"totalTracks",6)
   const button=findChild(page,"collectionSort")
   verify(button!==null)
   compare(button.text,"↑↓ Ordenar: Ordem original")
   page.chooseSort("plays")
   compare(page.rawRows().map(r=>r.uri).slice(0,3).join("|"),"spotify:track:fixture1|spotify:track:fixture2|spotify:track:fixture0")
   compare(button.text,"↑↓ Ordenar: Mais tocadas (Spotify) ↓")
   verify(App.catalogStats.requested.indexOf("album")>=0)
   page.chooseSort("original")
   compare(page.rawRows()[0].uri,"spotify:track:fixture0")
   compare(App.api.writes,0)
  }
  function test_collection_sort_loads_every_page(){
   tryCompare(page,"totalTracks",6)
   // Antes da 0.22.0 a ordenação parava em 500 faixas; a música da última página (606) ficava fora.
   App.api.pagedReads=0;page.nextUrl="/paged/1";page.totalTracks=606
   page.chooseSort("title")
   tryCompare(page,"loadingAll",false)
   compare(App.api.pagedReads,6)
   compare(page.rawRows().length,606)
   compare(page.rawRows()[0].name,"AAA última página")
   compare(page.nextUrl,"")
   compare(page.sortStatus,"")
   page.chooseSort("original")
   compare(page.rawRows()[0].uri,"spotify:track:fixture0")
   compare(App.api.writes,0)
   page.load()
   tryCompare(page,"totalTracks",6)
  }
  function test_collection_shake_and_position_use_every_page(){
   tryCompare(page,"totalTracks",6)
   // 0.22.1: o Shake carregava só até 500 músicas; agora sorteia a coleção inteira.
   App.api.pagedReads=0;page.nextUrl="/paged/1";page.totalTracks=606
   page.shakeList()
   tryCompare(page,"loadingAll",false)
   compare(App.api.pagedReads,6)
   compare(page.rawRows().length,606)
   verify(page.listShaken)
   compare(page.rawRows()[605].uri,"spotify:track:fixture0")
   page.restoreOrder()
   compare(page.rawRows()[0].uri,"spotify:track:fixture0")
   // Posição 1 → fim e fim → 1 sobre as 606.
   page.chooseSort("position")
   compare(page.sortLabel(page.sortMode,page.sortDescending),"Posição 1 → fim")
   compare(page.rawRows()[0].uri,"spotify:track:fixture0")
   page.chooseSort("position")
   compare(page.sortLabel(page.sortMode,page.sortDescending),"Posição fim → 1")
   compare(page.rawRows()[0].name,"AAA última página")
   compare(page.rawRows()[605].uri,"spotify:track:fixture0")
   // Tocar com Aleatório envia a coleção inteira; o núcleo escolhe as 500 da fila.
   page.randomPlayback=true;page.playFrom(0)
   compare(App.listeningMix.received.rows.length,606)
   verify(App.listeningMix.received.random)
   page.randomPlayback=false;page.chooseSort("original")
   compare(App.api.writes,0)
   page.load()
   tryCompare(page,"totalTracks",6)
  }
  function test_visual_order_and_playback_are_independent(){
   tryCompare(page,"totalTracks",6);let original=page.mixRows();compare(original.length,6);compare(original[0].uri,"spotify:track:fixture0");compare(original[0].artist,"Test Band");compare(original[0].year,1994)
   page.shakeList();verify(page.listShaken);compare(page.mixRows()[0].uri,"spotify:track:fixture1");page.restoreOrder();verify(!page.listShaken);compare(JSON.stringify(page.mixRows()),JSON.stringify(original));compare(App.api.writes,0)
   page.randomPlayback=true;page.discoveryPlayback=true;page.playFrom(2);compare(App.listeningMix.received.index,2);verify(App.listeningMix.received.random);verify(App.listeningMix.received.discover);compare(App.listeningMix.received.rows.length,6);compare(App.api.writes,0)
   wait(100);grabImage(page).save("collection-modes.png")
  }
  function test_song_seek_waits_for_release(){
   personalPanel.showSong();tryCompare(personalPanel,"visible",true);let pages=findChild(personalPanel,"songPages");tryCompare(pages,"contentY",0,3000);wait(350);let s=findChild(personalPanel,"songSeek");verify(s!==null);tryCompare(s,"visible",true);
   personal.seeks=[];let y=s.height/2;mousePress(s,s.width*0.25,y);mouseMove(s,s.width*0.5,y);mouseMove(s,s.width*0.75,y);
   personalPanel.position=1000;compare(personal.seeks.length,0);verify(s.value>s.to*0.6);
   mouseRelease(s,s.width*0.75,y);compare(personal.seeks.length,1);verify(Math.abs(personal.seeks[0]-s.to*0.75)<s.to*0.06);
   personalPanel.position=personal.seeks[0];compare(s.value,personal.seeks[0]);personalPanel.position=12345;tryCompare(s,"value",12345);personalPanel.close()
  }
  function test_theme_switch_restyles_seekbar(){
   compare(Theme.themes.length,9);compare(themedSeek.style.thumbShape,"circle");verify(!themedSeek.thumbVisible);
   App.theme.themeId="solar";compare(Theme.themeId,"solar");verify(Qt.colorEqual(Theme.accent,"#ff8a4c"));compare(themedSeek.style.thumbShape,"pill");verify(themedSeek.thumbVisible);compare(themedSeek.barHeight,5);
   App.theme.themeId="halloween";compare(themedSeek.style.thumbShape,"drop");verify(themedSeek.thumbVisible);
   App.theme.themeId="natal";compare(themedSeek.style.thumbShape,"star");verify(themedSeek.thumbVisible);verify(findChild(themedSeek,"christmasSurface").visible);
   App.theme.themeId="tonal";verify(Qt.colorEqual(Theme.accent,"#0d80bf"));compare(themedSeek.style.thumbShape,"circle")
  }
  function test_virada(){
   App.theme.themeId="virada";compare(themedSeek.style.thumbShape,"comet");verify(themedSeek.thumbVisible)
   personalPanel.showSong();tryCompare(personalPanel,"opened",true)
   let pages=findChild(personalPanel,"songPages");pages.currentIndex=0;wait(150)
   let badge=findChild(personalPanel,"viradaBadge");verify(badge!==null)
   compare(badge.elapsed(new Date(2026,11,31,23,59,49,999)),-10001)
   compare(badge.elapsed(new Date(2026,11,31,23,59,50)),-10000)
   compare(badge.elapsed(new Date(2026,11,31,23,59,59,999)),-1)
   compare(badge.elapsed(new Date(2027,0,1,0,0,0)),0)
   compare(badge.elapsed(new Date(2027,0,1,0,0,15)),-10001)
   compare(badge.elapsed(new Date(2028,0,1,0,0,4)),4000)
   grabImage(themedSeek.Window.window.contentItem).save("song-virada.png")
   personalPanel.close();App.theme.themeId="tonal"
  }
  function test_theme_dialog_applies_choice(){
   themeDialog.open();tryCompare(themeDialog,"opened",true);let card=findChild(themeDialog.contentItem,"theme_neon");verify(card!==null);
   mouseClick(card);compare(App.theme.themeId,"neon");verify(Theme.seek.glow);verify(card.chosen);
   wait(80);let scene=themedSeek.Window.window.contentItem;grabImage(scene).save("theme-dialog-neon.png");themeDialog.close();App.theme.themeId="solar";wait(80);grabImage(scene).save("collection-solar.png");App.theme.themeId="neon";
   personalPanel.showSong();tryCompare(personalPanel,"visible",true);let s=findChild(personalPanel,"songSeek");compare(s.look.thumbShape,"circle");verify(s.look.glow);wait(80);grabImage(themedSeek.Window.window.contentItem).save("song-neon.png");personalPanel.close();
   themeDialog.close();App.theme.themeId="tonal"
  }
  function test_song_controls_apply_directly(){
   let mix=App.listeningMix;personalPanel.showSong();tryCompare(personalPanel,"visible",true);
   let row=findChild(personalPanel,"songControls");verify(row!==null);
   for(let name of ["songShake","songRandom","songRepeat","songDiscovery","songQueueButton"])verify(findChild(personalPanel,name).visible,name);
   mix.applied=null;mix.committedRows=[personal.current,{uri:"spotify:track:x",title:"X"},{uri:"spotify:track:y",title:"Y"}];
   mouseClick(findChild(personalPanel,"songShake"));verify(mix.applied!==null);verify(mix.applied.shake);compare(mix.applied.rows.length,3);compare(mix.applied.rows[0].uri,"spotify:track:current");verify(!mix.applied.discovery);
   mix.applied=null;mix.committedRows=[];let refreshes=App.player.refreshes;
   mouseClick(findChild(personalPanel,"songDiscovery"));compare(App.player.refreshes,refreshes+1);verify(mix.applied!==null);verify(mix.applied.discovery);verify(!mix.applied.shake);compare(mix.applied.rows[0].uri,"spotify:track:current");compare(mix.applied.rows[1].uri,"spotify:track:next");
   mix.applied=null;mouseClick(findChild(personalPanel,"songRandom"));verify(mix.applied.random);
   let repeat=findChild(personalPanel,"songRepeat");App.player.repeatMode="off";let cycles=App.player.repeatCycles;mouseClick(repeat);compare(App.player.repeatCycles,cycles+1);compare(App.player.repeatMode,"context");verify(repeat.filled);
   mouseClick(repeat);compare(repeat.symbol,"repeat1");wait(300);let rp=repeat.mapToItem(null,0,0);console.log("REPEAT_AT "+Math.round(rp.x)+" "+Math.round(rp.y)+" "+Math.round(repeat.width)+" "+Math.round(repeat.height));grabImage(themedSeek.Window.window.contentItem).save("repeat-one-window.png");mouseClick(repeat);verify(!repeat.filled);
   wait(80);grabImage(themedSeek.Window.window.contentItem).save("song-controls.png");personalPanel.close()
  }
  function test_collection_error_is_visible_and_retry_opens_album_and_playlist(){
   App.api.collectionStatus=429;page.route={page:"album",params:{id:"blocked"}};wait(25);
   verify(page.loadError.indexOf("7200")>=0);verify(findChild(page,"collectionLoadFailure").visible);compare(page.rawRows().length,0);
   App.api.collectionStatus=200;mouseClick(findChild(page,"collectionRetry"));compare(page.loadError,"");compare(page.rawRows().length,6);verify(!findChild(page,"collectionLoadFailure").visible);
   App.api.collectionStatus=403;page.route={page:"playlist",params:{id:"list"}};wait(25);verify(page.loadError.indexOf("403")>=0);
   App.api.collectionStatus=200;page.retryFailed();compare(page.loadError,"");compare(page.title,"Fixture Playlist");compare(page.rawRows().length,6);
   page.route={page:"album",params:{id:"album"}};wait(25);
  }
  function test_collection_failed_more_keeps_rows_and_cancels_pending_mix(){
   page.route={page:"album",params:{id:"pagination"}};wait(25);compare(page.rawRows().length,6);
   page.nextUrl="/albums/album/tracks?offset=6";App.api.collectionStatus=429;page.loadingMix=true;page.pendingMix=function(){fail("failed paging applied mix")};page.fetchPage(page.nextUrl,page.serial);
   compare(page.rawRows().length,6);verify(page.loadError.length>0);verify(!page.loadingMix);compare(page.pendingMix,null);
   let applied=false;page.ensureMix(function(){applied=true});verify(!applied);
   App.api.collectionStatus=200;page.retryFailed();compare(page.rawRows().length,12);compare(page.loadError,"");
   page.route={page:"album",params:{id:"album"}};wait(25);
  }
  function test_collection_modes_apply_to_playing_queue(){
   let mix=App.listeningMix;mix.applied=null;tryCompare(page,"totalTracks",6);
   App.player.hasTrack=true;App.player.trackUri="spotify:track:fixture2";
   page.randomPlayback=true;verify(page.applyToPlaying());verify(mix.applied!==null);compare(mix.applied.rows[0].uri,"spotify:track:fixture2");compare(mix.applied.rows.length,6);verify(mix.applied.random);
   App.player.trackUri="spotify:track:elsewhere";mix.applied=null;verify(!page.applyToPlaying());compare(mix.applied,null);
   App.player.hasTrack=false;App.player.trackUri="";page.randomPlayback=false
  }
  function test_playlist_added_to_current_queue(){
   page.route={page:"playlist",params:{id:"list"}};wait(40);tryCompare(page,"totalTracks",6);App.player.playlistInsertions=[];
   page.addPlaylistToQueue();compare(App.player.playlistInsertions.length,1);compare(App.player.playlistInsertions[0].rows.length,6);compare(App.player.playlistInsertions[0].placement,2);compare(App.player.playlistInsertions[0].sourceTotal,6);
   page.route={page:"album",params:{id:"album"}};wait(25);tryCompare(page,"totalTracks",6);
   // 0.20.0: álbum inteiro na fila pelo mesmo caminho, com o total da coleção para o aviso de limite.
   const enqueue=findChild(page,"collectionEnqueue");verify(enqueue!==null);compare(enqueue.text,"Adicionar álbum à fila")
   page.addPlaylistToQueue();compare(App.player.playlistInsertions.length,2);compare(App.player.playlistInsertions[1].rows.length,6);compare(App.player.playlistInsertions[1].sourceTotal,6);compare(App.api.writes,0);
  }
  function test_volume_drag_keeps_pointer_and_endpoints(){
   let s=findChild(playerBar,"volumeSlider");verify(s!==null);App.player.volume=60;
   let y=s.height/2;mousePress(s,s.width*0.25,y);compare(App.player.volume,25);
   mouseMove(s,s.width*0.8,y);verify(Math.abs(App.player.volume-80)<=1);
   App.player.volume=10;verify(Math.abs(s.shownValue-0.8)<0.02);
   mouseRelease(s,s.width*0.8,y);verify(Math.abs(App.player.volume-80)<=1);verify(Math.abs(s.shownValue-0.8)<0.02);
   mouseClick(s,0,y);compare(App.player.volume,0);mouseClick(s,s.width-1,y);compare(App.player.volume,100);
  }
  function test_volume_wheel_respects_delta_and_horizontal(){
   let s=findChild(playerBar,"volumeSlider");App.player.volume=50;s.wheelRemainder=0;s.wheelStamp=0;
   mouseWheel(s,s.width/2,s.height/2,0,120);compare(App.player.volume,52);
   mouseWheel(s,s.width/2,s.height/2,0,240);compare(App.player.volume,56);
   mouseWheel(s,s.width/2,s.height/2,0,-120);compare(App.player.volume,54);
   mouseWheel(s,s.width/2,s.height/2,120,0);compare(App.player.volume,54);
   for(let i=0;i<4;i++)mouseWheel(s,s.width/2,s.height/2,0,30);
   compare(App.player.volume,56);App.player.volume=100;mouseWheel(s,s.width/2,s.height/2,0,120);compare(App.player.volume,100);
  }
  function test_mute_restores_last_volume(){
   App.player.volume=83;let mute=findChild(playerBar,"muteButton");verify(mute!==null);
   mouseClick(mute);compare(App.player.volume,0);mouseClick(mute);compare(App.player.volume,83);
  }
  function test_christmas_player_bar_fits_and_song_panel_has_santa(){
   App.theme.themeId="natal";compare(Theme.playerBarHeight,104);playerBar.height=104;playerBar.y=676;App.player.hasTrack=true;wait(200);
   const bar=findChild(playerBar,"transportControls").parent;const surface=findChild(themedSeek.parent===null?playerBar:playerBar,"christmasSurface");verify(surface!==null);
   const seekRow=surface.parent;const bottom=seekRow.mapToItem(playerBar,0,surface.y+surface.height).y;verify(bottom<=104,"seek must stay inside the bar: "+bottom);
   grabImage(playerBar.Window.window.contentItem).save("player-bar-natal.png");playerBar.height=80;playerBar.y=700;
   personal.current=Object.assign({},personal.current,{image:Qt.resolvedUrl("../halloween-ui/cover.png")});personalPanel.showSong();wait(700);
   const santa=findChild(personalPanel.contentItem||personalPanel,"christmasSanta");verify(santa!==null,"song page has Santa");
   console.log("SANTA",santa.visible,santa.status,santa.width,santa.frameCount);grabImage(playerBar.Window.window.contentItem).save("song-panel-natal.png");personalPanel.close();App.theme.themeId="tonal";
  }
  function test_halloween_player_bar_and_song_panel(){
   App.theme.themeId="halloween";compare(Theme.playerBarHeight,100);playerBar.height=100;wait(120);grabImage(themedSeek.Window.window.contentItem).save("player-bar-halloween.png");playerBar.height=80;
   personalPanel.showSong();wait(150);grabImage(themedSeek.Window.window.contentItem).save("song-panel-halloween.png");personalPanel.close();App.theme.themeId="tonal";
  }
  function test_player_bar_has_all_controls(){
   let mix=App.listeningMix;let row=findChild(playerBar,"transportControls");verify(row!==null);
   let names=[];for(let i=0;i<row.children.length;i++)names.push(row.children[i].objectName||row.children[i].toString().split("_")[0]);
   compare(names[0],"shakeButton");compare(names[1],"randomButton");compare(names[5],"repeatButton");compare(names[6],"discoveryButton");
   App.player.hasTrack=true;App.player.trackUri="spotify:track:current";mix.committedRows=[personal.current,{uri:"spotify:track:x"},{uri:"spotify:track:y"}];mix.applied=null;
   mouseClick(findChild(playerBar,"shakeButton"));verify(mix.applied!==null&&mix.applied.shake);compare(mix.applied.rows.length,3);
   mix.applied=null;mouseClick(findChild(playerBar,"discoveryButton"));verify(mix.applied.discovery&&!mix.applied.shake);
   let cycles=App.player.repeatCycles;mouseClick(findChild(playerBar,"repeatButton"));compare(App.player.repeatCycles,cycles+1);
   wait(80);grabImage(playerBar).save("player-bar-controls.png");
   App.player.hasTrack=false;App.player.trackUri="";App.player.repeatMode="off";mix.committedRows=[]
  }
  function test_transitions_dialog_from_player_bar(){
   let button=findChild(playerBar,"transitionsButton");verify(button!==null);verify(!button.filled);
   mouseClick(button);let dialog=null;tryVerify(()=>{dialog=findChild(playerBar.Window.window.contentItem.parent?playerBar.Window.window.contentItem:playerBar,"transitionsDialog")||null;if(!dialog){const loader=playerBar.children.find(c=>c.item&&c.item.objectName==="transitionsDialog");dialog=loader?loader.item:null}return dialog!==null&&dialog.visible},3000);
   let toggle=findChild(dialog.contentItem,"transitionsEnabled");verify(toggle!==null);mouseClick(toggle);verify(App.player.transitionsEnabled);verify(button.filled);
   let echo=findChild(dialog.contentItem,"transition_echo");verify(echo!==null&&echo.enabled);mouseClick(echo);compare(App.player.transitionEffect,"echo");
   for (let id of ["orbit","reverse","radio","pulse","flanger"]) {
    let item=findChild(dialog.contentItem,"transition_"+id);verify(item!==null&&item.enabled);item.click();compare(App.player.transitionEffect,id)
   }
   let slider=findChild(dialog.contentItem,"transitionSeconds");verify(slider!==null);compare(slider.from,3);compare(slider.to,10);slider.value=9;slider.moved();compare(App.player.transitionSeconds,9);let intro=findChild(dialog.contentItem,"transitionIntroSeconds");verify(intro!==null);compare(intro.from,3);compare(intro.to,10);intro.value=4;intro.moved();compare(App.player.transitionIntroSeconds,4);compare(App.player.transitionSeconds,9);
   wait(80);grabImage(playerBar.Window.window.contentItem).save("transitions-dialog.png");let first=findChild(dialog.contentItem,"transition_random");verify(first.indicator.x<first.width/3,"radio indicator stays on the left");
   dialog.close();App.player.transitionsEnabled=false;App.player.transitionEffect="random";App.player.transitionSeconds=6;App.player.transitionIntroSeconds=6
  }
 }
}''',encoding='utf-8')
qt=Path(os.environ.get('QTDIR',ROOT/'out/tools/Qt/6.8.3/msvc2022_64'));env=os.environ.copy();env.update(QT_QPA_PLATFORM='offscreen',QT_QUICK_BACKEND='software',QSG_RENDER_LOOP='basic',QT_FORCE_STDERR_LOGGING='1',QT_QUICK_CONTROLS_STYLE='Basic',QT_PLUGIN_PATH=str(qt/'plugins'),QML_IMPORT_PATH=str(OUT),QT_QPA_FONTDIR=str(ROOT/'out/text-playlist-ui/fonts'))
try:
 r=subprocess.run([str(qt/'bin/qmltestrunner.exe'),'-input',str(OUT/'tst_mix.qml'),'-o',str(OUT/'results.txt')+',txt'],cwd=OUT,env=env,capture_output=True,text=True,timeout=50,creationflags=subprocess.CREATE_NO_WINDOW)
except subprocess.TimeoutExpired as error:
 (OUT/'timeout-stderr.log').write_bytes(error.stderr or b'');(OUT/'timeout-stdout.log').write_bytes(error.stdout or b'');raise
(OUT/'stderr.log').write_text(r.stderr,encoding='utf-8');print((OUT/'results.txt').read_text(encoding='utf-8',errors='replace'));print(r.stderr[-4000:] if r.returncode else '');raise SystemExit(r.returncode)
