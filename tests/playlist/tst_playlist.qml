import QtQuick
import QtQuick.Controls
import QtTest

Item {
    id:host;width:1040;height:880
    Rectangle {anchors.fill:parent;color:"#101112"}
    QtObject {
        id:mock
        property var rows:[]
        property bool busy:false
        property bool syncing:false
        property string status:"Cole músicas de um show ou uma lista de faixas."
        property string detectedArtist:""
        property string cover:""
        property string savedId:""
        property int selectedCount:0
        property var details:({})
        property int spotifyWrites:0
        property int retries:0
        property string targetId:""
        property bool dirty:false
        property var drafts:[]
        property var batches:[]
        property var pins:({})
        property int savedDrafts:0
        property int discards:0
        property bool hasSearchLog:rows.length>0
        property int logs:0
        function searchLogFile(){return "file:///C:/Temp/log-busca.txt"}
        function saveSearchLog(url){logs++;status="Log da busca salvo em "+url;return true}
        property int quotaReads:0
        property var quota:({})
        function quotaState(){quotaReads++;return quota}
        property var summary:({active:rows.length,replacedTotal:0,toSave:selectedCount})
        function refreshDrafts(){}
        function saveDraft(name){savedDrafts++;dirty=false;drafts=[{id:"d1",name:name||"Rascunho de teste",total:rows.length,selected:selectedCount,pending:rows.length-selectedCount,updatedAt:"2026-11-28T10:00:00Z",recovery:false}];status="Rascunho salvo";return true}
        function discardChanges(){discards++;dirty=false;rows=[]}
        function loadDraft(id){parse("",0,"");dirty=false;return true}
        function deleteDraft(id){drafts=[];return true}
        function renameDraft(id,name){return true}
        function previewBatch(text,format,artist){const lines=text.split("\n").filter(l=>l.trim().length);return {count:lines.length,newCount:lines.length,duplicates:[],repeatedList:false,pending:[{requestId:4,artist:"Banda 3",title:"Música 3",section:"wrongArtist"}]}}
        function addBatch(text,format,artist,mode,ids,dup){const lines=text.split("\n").filter(l=>l.trim().length);let updated=rows.slice();for(const l of lines)updated.push({requestId:updated.length+1,artist:l.split(" - ")[0],title:l.split(" - ")[1],status:"Encontrada",match:"EXACT_MATCH",section:"selected",batchId:"b2",choice:0,selected:true,manual:false,ignored:false,candidates:[{title:l.split(" - ")[1],artist:l.split(" - ")[0],album:"Novo",image:"",requestedArtist:true,group:"requested"}]});
            rows=updated;selectedCount=updated.filter(r=>r.selected).length;batches=[{batchId:"b1"},{batchId:"b2"}];dirty=true;lastMode=mode;return true}
        property string lastMode:""
        property string overLimit:""
        function undoLastBatch(){rows=rows.filter(r=>r.batchId!=="b2");batches=[{batchId:"b1"}];return true}
        function pinArtist(row,c){pins={"scrawl":{id:"x",name:"Scrawl",album:"Smallmouth"}};return true}
        function setTargetPlaylist(id){targetId=id;return true}
        function cancel(){}
        // Sections mirror TextPlaylistImport::sectionOf: 25 selected, 4 not found (homonyms only), 1 live alternate.
        function parse(text,format,artist){targetId="";spotifyWrites=0;let generated=[];for(let i=0;i<30;i++){let missing=i%7===3,review=i===14;
            const homonym={title:"Música "+i,artist:"Outra Banda",album:"Álbum homônimo",image:"",match:"WRONG_ARTIST",matchLabel:"Artista errado",reason:"Mesmo título, artista não corresponde (Outra Banda)",requestedArtist:false}
            const own={title:review?"Música "+i+" - Live":"Música "+i,artist:"Banda "+i,album:"Álbum sintético",image:"",match:review?"ALTERNATE_VERSION":"EXACT_MATCH",matchLabel:review?"Versão alternativa":"Encontrada",
                reason:review?"Artista confirmado (ID Spotify); versão ao vivo (pedido: estúdio)":"Artista confirmado (ID Spotify); título idêntico",requestedArtist:true}
            generated.push({requestId:i+1,artist:i===0?"Veruca Salt":"Banda "+i,title:i===0?"Seether":"Música "+i,status:missing?"Não encontrada":review?"Versão alternativa":"Encontrada",
                match:missing?"NOT_FOUND":review?"ALTERNATE_VERSION":"EXACT_MATCH",section:missing?"wrongArtist":review?"alternate":"selected",reason:missing?"Nenhuma gravação com esse título; 1 resultado(s) de outros artistas separados":"",
                choice:missing?-1:0,selected:!missing&&!review,manual:false,ignored:false,batchId:"b1",candidates:missing?[homonym]:[own,homonym]})}rows=generated;selectedCount=25;dirty=generated.length>0;batches=[{batchId:"b1"}]}
        function search(){status="Revise as gravações antes de salvar."}
        function sectionOf(r){return r.ignored?"ignored":r.selected&&r.choice>=0?"selected":r.match==="ALTERNATE_VERSION"?"alternate":"wrongArtist"}
        function update(row,changes){let updated=rows.slice();updated[row]=Object.assign({},updated[row],changes);updated[row].section=sectionOf(updated[row]);rows=updated;selectedCount=updated.filter(r=>r.selected&&r.choice>=0).length}
        function choose(row,candidate,on){dirty=true;update(row,{choice:candidate,selected:on,manual:true,ignored:!on,status:on?"Escolha manual":"Ignorada"})}
        function ignore(row){update(row,{selected:false,manual:true,ignored:true,status:"Ignorada"})}
        function retry(row){retries++;update(row,{manual:false,ignored:false})}
        function edit(row,artist,title){edited={row:row,artist:artist,title:title,search:false}}
        // 0.28.0: sugestões, perfil com outro nome e confirmação de versões não seguras.
        property var edited:null
        property var suggestions:[]
        property string suggestionStatus:""
        property var profileHints:[]
        property var typed:[]
        property int asks:0
        property int opens:0
        property int closes:0
        property string chosenUri:""
        property string usedArtist:""
        property var investigated:null
        property var pinnedProfile:null
        function editAndSearch(row,artist,title){edited={row:row,artist:artist,title:title,search:true};return true}
        function openSuggestions(row){opens++;typed=[];suggestions=[songOption("a","GIRL'S TALK","花冷え。","HOT TOPIC (2026)","mais 1 edição","")]}
        function songOption(id,title,artist,detail,note,caution){return {kind:"track",uri:"spotify:track:"+id,title:title,artist:artist,image:"",detail:detail,note:note,caution:caution}}
        function typeSuggestion(artistField,text){typed=typed.concat([[artistField,text]])
            suggestions=artistField?[{kind:"artist",id:"HANAHANAHANAHANAHANA01",title:"花冷え。",detail:"Nome do artista no Spotify",note:"",caution:""}]
                :[songOption("a","GIRL'S TALK","花冷え。","HOT TOPIC (2026)","",""),songOption("b","GIRL'S TALK - Live","花冷え。","Live (2025)","Outra versão","Esta é outra versão (ao vivo, acústica, remix ou alternativa).")]
            suggestionStatus="Sugestões do que já foi carregado, sem consultar o Spotify"}
        function askSuggestions(){asks++}
        function useArtistSuggestion(id,name,title){usedArtist=name;suggestions=[]}
        function chooseSuggestion(uri){chosenUri=uri;return true}
        function closeSuggestions(){closes++;suggestions=[]}
        function investigate(row,artist,deep){investigated=[row,artist,deep]}
        function pinProfile(artist,id,name){pinnedProfile=[artist,id,name];profileHints=[];return true}
        function unpinArtist(key){pins=({})}
        function move(row,direction){}
        function clearCover(){cover=""}
        function setCover(url){return true}
        function saveLocal(name,description,dedup){if(overLimit)return false;savedId="local-fixture";details={name:name,description:description,cover:"",tracks:["uri"],appendMode:targetId.length>0,spotifyId:targetId};status="Playlist salva no Tonalify. Deseja salvar também no Spotify?";return true}
        function sync(pub){spotifyWrites++;status="Playlist salva no Tonalify e no Spotify."}
    }
    // 0.20.0: fontes sintéticas do diálogo de exportação (biblioteca pessoal + conta Spotify).
    QtObject {
        id:exportApp
        property var exported:null
        property bool csv:false
        property bool semicolon:false
        property QtObject music: QtObject {
            property var playlists:[{id:"p1",name:"Rock pessoal"}]
            function playlistDetails(id){return {description:"Minhas",spotifyId:""}}
            function playlistTracks(id){return [{title:"Seether",artist:"Veruca Salt",album:"Eight Arms",uri:"spotify:track:aaaaaaaaaaaaaaaaaaaaaa",provider:"Spotify",durationMs:196000},
                                                {title:"Shove",artist:"L7",album:"Bricks",uri:"",provider:"Arquivo local",durationMs:-1}]}
        }
        property QtObject auth: QtObject { property bool authenticated:true }
        property QtObject api: QtObject {
            function call(method,path,query,body,done){
                if(path==="/me/playlists")done(200,{items:[{id:"mine",name:"Minha Spotify",owner:{id:"me1",display_name:"Eu"},"public":false,items:{total:1}},
                                                          {id:"other",name:"Editorial",owner:{id:"spotify",display_name:"Spotify"},"public":true,items:{total:50}}],next:null})
                else if(path==="/playlists/mine/items")done(200,{items:[{added_at:"2026-12-01T10:00:00Z",item:{name:"Come as You Are",artists:[{name:"Nirvana"}],
                                                          album:{name:"Nevermind",release_date:"1991-09-24"},uri:"spotify:track:bbbbbbbbbbbbbbbbbbbbbb",duration_ms:219000}}],next:null})
                else done(404,null)
            }
        }
        function exportPlaylists(list,folder,asCsv,semi){exportApp.exported=list;exportApp.csv=asCsv;exportApp.semicolon=semi
            return {ok:true,written:list.map(p=>p.name+".csv"),failed:[],tracks:list.reduce((n,p)=>n+p.tracks.length,0)}}
        function openFolder(folder){}
    }
    TextPlaylistDialog {id:wizard;controller:mock;parent:host}
    TestCase {
        name:"TextPlaylistScreen";when:windowShown
        function init(){mock.dirty=false;mock.rows=[];mock.drafts=[];mock.batches=[];mock.selectedCount=0;mock.quota={};mock.quotaReads=0}
        function openReview(){mock.parse("",0,"");wizard.fresh();wizard.step=1;wizard.filter="all";tryCompare(wizard,"opened",true);tryCompare(findChild(host,"reviewList"),"count",30)}
        function openEditor(){openReview();wizard.openEdit(3,mock.rows[3]);const dialog=findChild(host,"editSearchDialog");tryCompare(dialog,"opened",true);tryVerify(()=>findChild(host,"editTitle").activeFocus);return dialog}
        function closeAll(){mock.dirty=false;wizard.close();tryCompare(wizard,"opened",false)}
        function test_suggestions_open_without_typing_and_keyboard_choice_is_final(){
            mock.edited=null;mock.chosenUri="";const dialog=openEditor(),list=findChild(host,"suggestionList")
            compare(mock.typed.length,0);compare(list.count,1)   // preencher os campos não conta como digitação
            keyClick(Qt.Key_G);compare(mock.typed.length,1);compare(mock.typed[0][0],false);compare(list.count,2)
            grabImage(host).save("suggestions.png")
            keyClick(Qt.Key_Down);compare(dialog.current,0);keyClick(Qt.Key_Down);compare(dialog.current,1);keyClick(Qt.Key_Down);compare(dialog.current,1);keyClick(Qt.Key_Up);compare(dialog.current,0)
            keyClick(Qt.Key_Return);tryCompare(dialog,"opened",false);compare(mock.chosenUri,"spotify:track:a");compare(mock.edited,null);verify(mock.closes>0)
            closeAll()
        }
        function test_suggestion_escape_closes_the_list_first(){
            const dialog=openEditor(),list=findChild(host,"suggestionList");keyClick(Qt.Key_G);compare(list.count,2)
            keyClick(Qt.Key_Escape);compare(list.count,0);verify(dialog.opened)
            keyClick(Qt.Key_Escape);tryCompare(dialog,"opened",false);verify(wizard.opened);verify(!findChild(host,"exitDraftDialog").opened)
            closeAll()
        }
        function test_other_version_needs_confirmation(){
            mock.chosenUri="";const dialog=openEditor(),confirm=findChild(host,"suggestionConfirmDialog");keyClick(Qt.Key_G);keyClick(Qt.Key_Down);keyClick(Qt.Key_Down);keyClick(Qt.Key_Return)
            tryCompare(confirm,"opened",true);compare(mock.chosenUri,"");mouseClick(findChild(host,"suggestionConfirmUse"));tryCompare(dialog,"opened",false);compare(mock.chosenUri,"spotify:track:b")
            closeAll()
        }
        function test_artist_suggestion_and_explicit_saving(){
            mock.edited=null;mock.asks=0;let dialog=openEditor();const artist=findChild(host,"editArtist")
            artist.forceActiveFocus();artist.selectAll();keyClick(Qt.Key_H);compare(mock.typed[0][0],true);keyClick(Qt.Key_Down);keyClick(Qt.Key_Return)
            compare(artist.text,"花冷え。");compare(mock.usedArtist,"花冷え。");verify(dialog.opened)
            mouseClick(findChild(host,"suggestionAsk"));compare(mock.asks,1)
            mouseClick(findChild(host,"editSaveSearch"));tryCompare(dialog,"opened",false);compare(mock.edited.search,true);compare(mock.edited.row,3);compare(mock.edited.artist,"花冷え。")
            closeAll();dialog=openEditor();mouseClick(findChild(host,"editSaveOnly"));tryCompare(dialog,"opened",false);compare(mock.edited.search,false)
            closeAll()
            mock.quota={error:{message:"Pausa"},retry_allowed:false};dialog=openEditor();verify(!findChild(host,"editSaveSearch").enabled);verify(findChild(host,"editSaveOnly").enabled);verify(!findChild(host,"suggestionAsk").enabled)
            dialog.close();mock.quota={};closeAll()
        }
        function test_unsafe_checkbox_asks_first_and_shows_the_reason(){
            openReview();const rows=mock.rows.slice();const own=Object.assign({},rows[14].candidates[0],{safe:false});rows[14]=Object.assign({},rows[14],{candidates:[own]});mock.rows=rows
            wizard.filter="alternate";const list=findChild(host,"reviewList");tryCompare(list,"count",1)
            const box=findChild(list.itemAtIndex(0),"reviewInclude"),confirm=findChild(host,"confirmUnsafeDialog");verify(box.Accessible.name.indexOf("Confirmar esta gravação")===0)
            mouseClick(box);tryCompare(confirm,"opened",true);compare(mock.rows[14].selected,false);compare(box.checked,false);verify(findChild(host,"confirmUnsafeText").text.indexOf("versão ao vivo")>0)
            mouseClick(findChild(host,"confirmUnsafeAccept"));tryCompare(confirm,"opened",false);compare(mock.rows[14].selected,true);compare(mock.rows[14].manual,true)
            closeAll()
        }
        function test_limit_is_checked_when_saving(){
            openReview();mock.overLimit="A playlist aceita até 500 músicas e há 517 selecionadas. Desmarque 17 para salvar.";compare(findChild(host,"overLimit").text,mock.overLimit);verify(findChild(host,"addMoreSongs").enabled)
            const next=findChild(host,"playlistContinue");mouseClick(next);tryCompare(wizard,"step",2);mouseClick(next);tryCompare(wizard,"step",1);compare(wizard.filter,"selected")
            mock.overLimit="";closeAll()
        }
        function test_profile_hint_and_light_investigation(){
            mock.profileHints=[{artist:"HANABIE.",id:"HANAHANAHANAHANAHANA01",name:"花冷え。",lines:9,recordings:14}];openReview()
            const accept=findChild(wizard.contentItem,"acceptProfile");verify(accept!==null);tryCompare(accept,"enabled",true);wait(50);grabImage(host).save("profile-hint.png");mouseClick(accept);compare(mock.pinnedProfile[0],"HANABIE.");compare(mock.pinnedProfile[2],"花冷え。")
            const help=findChild(host,"modeHelp").text;findChild(host,"searchMode").currentIndex=1;verify(findChild(host,"modeHelp").text!==help);findChild(host,"searchMode").currentIndex=0
            closeAll()
        }
        function test_quota_blocks_only_search_and_stops_timer_on_close(){
            mock.quota={error:{message:"Quota de consultas do Spotify esgotada. Novas tentativas em 17 h 36 min 07 s."},
                        spoken:"Quota de consultas do Spotify esgotada. Novas tentativas em 17 horas, 36 minutos e 7 segundos.",
                        retry_allowed:false}
            mock.status="Busca pausada"
            mock.parse("",0,"")
            wizard.fresh();wizard.step=1;tryCompare(wizard,"opened",true)
            const button=findChild(host,"searchPending"), notice=findChild(host,"importNotice")
            verify(notice.text.includes("17 h 36 min 07 s"))
            verify(!button.enabled);verify(findChild(host,"saveDraftButton").enabled)
            verify(findChild(host,"addMoreSongs").enabled)
            const firstRead=mock.quotaReads
            tryVerify(()=>mock.quotaReads>firstRead,2500)
            mock.quota={}
            tryCompare(button,"enabled",true,2500)
            compare(notice.text,"Você já pode tentar novamente.")
            mock.dirty=false;wizard.close();tryCompare(wizard,"opened",false)
            const closedReads=mock.quotaReads;wait(1100);compare(mock.quotaReads,closedReads)
        }
        function test_local_first_native_wizard(){
            wizard.fresh();tryCompare(wizard,"visible",true)
            const input=findChild(host,"playlistTextInput"),next=findChild(host,"playlistContinue")
            verify(input!==null);input.text="Veruca Salt - Seether\nL7 - Shove"
            mouseClick(next);tryCompare(wizard,"step",1);compare(mock.spotifyWrites,0)
            const filter=findChild(host,"missingFilter"),list=findChild(host,"reviewList");verify(filter!==null&&list!==null);tryCompare(list,"count",30);compare(filter.text,"Só pendências (5)")
            mouseClick(filter);tryCompare(list,"count",5);mouseClick(filter);tryCompare(list,"count",30)
            compare(wizard.sectionCount("wrongArtist"),4);compare(wizard.sectionCount("alternate"),1);compare(wizard.sectionCount("selected"),25)
            wizard.filter="wrongArtist";tryCompare(list,"count",4);wizard.filter="all";tryCompare(list,"count",30)
            list.contentY=480;wait(60);const beforeY=list.contentY;wizard.chooseReview(1,0,false);wait(80);compare(list.contentY,beforeY);compare(mock.selectedCount,24)
            compare(wizard.sectionCount("ignored"),1)
            grabImage(host).save("review.png")
            // Homonyms are listed apart in "Escolher gravação" and need confirmation.
            const entries=wizard.versionEntries(mock.rows[2].candidates);compare(entries.length,4);verify(entries[0].header.indexOf("artista solicitado")>0);compare(entries[1].requestedArtist,true);verify(entries[2].header!==undefined);compare(entries[3].requestedArtist,false)
            const only=wizard.versionEntries(mock.rows[3].candidates);verify(only[0].header.indexOf("Nenhuma gravação do artista pedido")===0)
            mouseClick(next);tryCompare(wizard,"step",2)
            findChild(host,"importPlaylistName").text="Guitarras de hoje"
            findChild(host,"importPlaylistDescription").text="Uma coleção criada a partir de texto"
            grabImage(host).save("details.png")
            mouseClick(next);tryCompare(wizard,"step",3);compare(mock.details.name,"Guitarras de hoje");compare(mock.spotifyWrites,0)
            grabImage(host).save("local-saved.png")
            mouseClick(findChild(host,"playlistSendSpotify"));compare(mock.spotifyWrites,1)
            mock.dirty=false;wizard.close()
        }
        function test_search_log_button(){
            mock.parse("",0,"");wizard.fresh();wizard.step=1;tryCompare(wizard,"opened",true)
            mock.parse("",0,"");mock.dirty=false;const button=findChild(host,"downloadSearchLog");verify(button!==null);tryCompare(button,"enabled",true);verify(button.width>0&&button.visible)
            mock.busy=true;compare(button.enabled,false);mock.busy=false
            const file=findChild(wizard,"searchLogFile");verify(file!==null);file.accepted();compare(mock.logs,1);verify(mock.status.includes("Log da busca salvo"))
            compare(mock.rows.length,30);compare(mock.spotifyWrites,0);grabImage(host).save("search-log.png")
            mock.dirty=false;wizard.close();tryCompare(wizard,"opened",false)
        }
        function test_draft_exit_and_more_songs(){
            wizard.fresh();const input=findChild(host,"playlistTextInput"),next=findChild(host,"playlistContinue");input.text="Scrawl - Charles"
            mouseClick(next);tryCompare(wizard,"step",1)
            // Exit with unsaved work: the dialog offers exactly three actions; "Continuar editando" keeps everything.
            wait(150);mouseClick(findChild(host,"playlistClose"));const exit=findChild(wizard,"exitDraftDialog");verify(exit!==null);tryCompare(exit,"opened",true)
            for(const name of ["exitSaveDraft","exitDiscard","exitKeepEditing"])verify(findChild(exit.contentItem,name)!==null,name)
            grabImage(host).save("exit-dialog.png")
            mouseClick(findChild(exit.contentItem,"exitKeepEditing"));tryCompare(exit,"opened",false);compare(wizard.visible,true);compare(mock.rows.length,30)
            // Esc does not discard either.
            keyClick(Qt.Key_Escape);tryCompare(exit,"opened",true);mouseClick(findChild(exit.contentItem,"exitKeepEditing"));tryCompare(exit,"opened",false);compare(mock.discards,0)
            // More songs for the same playlist.
            mouseClick(findChild(host,"addMoreSongs"));const add=findChild(wizard,"addSongsDialog");tryCompare(add,"opened",true)
            findChild(add.contentItem,"addSongsText").text="Nova A - Extra 1\nNova B - Extra 2\nNova C - Extra 3";mouseClick(findChild(add.contentItem,"addPreview"))
            tryVerify(()=>findChild(add.contentItem,"addPreviewText").text.indexOf("3 referência")===0)
            grabImage(host).save("add-songs.png")
            mouseClick(findChild(add.contentItem,"addConfirm"));tryCompare(add,"opened",false);compare(mock.rows.length,33);compare(mock.lastMode,"add");compare(wizard.filter,"batch")
            tryCompare(findChild(host,"reviewList"),"count",3);verify(findChild(host,"undoBatch").visible)
            grabImage(host).save("review-added.png")
            // Save draft and leave; the entry screen then offers "Continuar rascunho".
            mouseClick(findChild(host,"playlistClose"));tryCompare(exit,"opened",true);mouseClick(findChild(exit.contentItem,"exitSaveDraft"))
            tryCompare(wizard,"visible",false);compare(mock.savedDrafts,1)
            wizard.fresh();tryCompare(wizard,"visible",true);compare(wizard.step,0);const panel=findChild(host,"draftsPanel");verify(panel.visible)
            grabImage(host).save("drafts-entry.png")
            mouseClick(findChild(panel,"draftContinue"));tryCompare(wizard,"step",1)
            // Leave without saving: the saved draft stays.
            mock.dirty=true;mouseClick(findChild(host,"playlistClose"));tryCompare(exit,"opened",true);mouseClick(findChild(exit.contentItem,"exitDiscard"))
            tryCompare(wizard,"visible",false);compare(mock.discards,1);compare(mock.drafts.length,1)
        }
        function test_existing_playlist_destination(){
            wizard.playlistTargets=[{id:"abcdefghijklmnopqrstuv",name:"Playlist de destino"}]
            wizard.fresh();const input=findChild(host,"playlistTextInput"),next=findChild(host,"playlistContinue");input.text="Veruca Salt - Seether"
            mouseClick(next);tryCompare(wizard,"step",1);mouseClick(next);tryCompare(wizard,"step",2)
            const target=findChild(host,"importTargetPlaylist");verify(target!==null);tryCompare(target,"count",2);target.currentIndex=1
            mouseClick(next);tryCompare(wizard,"step",3);compare(mock.targetId,"abcdefghijklmnopqrstuv");compare(mock.details.appendMode,true);compare(mock.spotifyWrites,0)
            compare(findChild(host,"playlistSendSpotify").text,"Adicionar músicas à playlist");mouseClick(findChild(host,"playlistSendSpotify"));compare(mock.spotifyWrites,1)
            wizard.close();wizard.playlistTargets=[]
        }
        function test_export_saved_playlists(){
            wizard.fresh();tryCompare(wizard,"opened",true)
            const dialog=findChild(host,"playlistExportDialog");verify(dialog!==null)
            dialog.app=exportApp;dialog.nav={me:{id:"me1"}}
            mouseClick(findChild(host,"exportSavedPlaylists"));tryCompare(dialog,"opened",true)
            compare(dialog.entries.length,3)
            verify(dialog.entries[1].exportable);verify(!dialog.entries[2].exportable)
            verify(dialog.entries[2].reason.includes("suas ou colaborativas"))
            dialog.setChecked("personal:p1",true);dialog.setChecked("spotify:mine",true);dialog.setChecked("spotify:other",true)
            compare(dialog.checkedCount,2)
            findChild(host,"exportCsv").checked=true
            dialog.start("file:///C:/exportacao-sintetica")
            tryVerify(()=>exportApp.exported!==null)
            compare(exportApp.exported.length,2);compare(exportApp.exported[0].tracks.length,2)
            compare(exportApp.exported[0].source,"Biblioteca pessoal")
            compare(exportApp.exported[1].tracks[0].artists[0],"Nirvana");compare(exportApp.exported[1].tracks[0].addedAt,"2026-12-01T10:00:00Z")
            compare(exportApp.exported[1].visibility,"Fora do perfil do Spotify");verify(exportApp.csv);verify(exportApp.semicolon)
            const status=findChild(host,"exportStatus").text
            verify(status.includes("2 arquivos salvos"),status);verify(status.includes("3 músicas"),status)
            dialog.close();tryCompare(dialog,"opened",false);wizard.close()
        }
    }
}
