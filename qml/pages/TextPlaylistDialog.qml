import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Dialog {
    id: root
    required property var controller
    property int step: 0
    // Section filter: same section names as TextPlaylistImport::sectionOf (Windows) and TextPlaylistWizard (Android).
    property string filter: "all"
    readonly property var sections: [{key:"all",label:"Todas"},{key:"pending",label:"Pendências"},{key:"selected",label:"Encontradas e selecionadas"},{key:"equivalent",label:"Equivalentes para confirmar"},
        {key:"alternate",label:"Versões alternativas"},{key:"ambiguous",label:"Artista ambíguo (cadastros)"},{key:"wrongArtist",label:"Só artista errado"},{key:"notFound",label:"Não encontradas"},
        {key:"unavailable",label:"Indisponíveis na região"},{key:"deep",label:"Aguardando investigação"},{key:"error",label:"Busca incompleta / erro"},{key:"duplicate",label:"Já está na playlist"},{key:"ignored",label:"Ignoradas"},
        {key:"replaced",label:"Substituídas"},{key:"batch",label:"Só adicionadas agora"},{key:"waiting",label:"Aguardando busca"}]
    readonly property string lastBatch: controller.batches.length?controller.batches[controller.batches.length-1].batchId:""
    property string exitAction: "close"
    property var batchPreview: ({})
    property var quota: ({})
    property bool sawQuota: false
    readonly property bool quotaLocked: !!quota.error && !quota.retry_allowed
    function refreshQuota() {
        if (typeof controller.quotaState !== "function") return
        quota = controller.quotaState()
        if (quota.error) sawQuota = true
    }
    Timer { objectName:"quotaCountdown";interval:1000; repeat:true; running:root.opened && root.step===1 && root.sawQuota
            && !!root.quota.error && root.quotaLocked && root.parent && root.parent.Window.active; onTriggered:root.refreshQuota() }
    onStepChanged: if(step===1) refreshQuota()
    onOpened: {sawQuota=false;refreshQuota()}
    // Leaving with unsaved review work always asks (V3.1 section 13): X, Fechar, Esc and "Interpretar" again.
    function requestExit(action){exitAction=action||"close";if(controller.dirty&&controller.rows.length>0&&step>0&&step<3&&!controller.syncing)exitDialog.open();else proceed()}
    function proceed(){if(exitAction==="parse")startParse();else close()}
    function startParse(){controller.parse(sourceText.text,format.currentIndex,artist.text);if(controller.rows.length){step=1;filter="all";controller.search(false)}}
    function groupTitle(g){return g==="requested"?"Correspondências do artista solicitado":g==="versions"?"Outras versões e edições do mesmo artista":g==="homonyms"?"Cadastros homônimos a revisar":"Resultados não correspondentes (outros artistas ou músicas)"}
    property var playlistTargets: Playlists.editable || []
    function inSection(row,key){const section=row.section||"waiting";if(key==="batch")return row.batchId===lastBatch&&section!=="replaced";if(section==="replaced")return key==="replaced"||key==="all";
        return key==="all"||key===section||(key==="pending"&&section!=="selected"&&section!=="ignored")}
    function sectionCount(key){let count=0;for(let i=0;i<controller.rows.length;i++)if(inSection(controller.rows[i],key))count++;return count}
    function missingCount(){return sectionCount("pending")}
    function reviewRows(){const result=[];for(let i=0;i<controller.rows.length;i++)if(inSection(controller.rows[i],filter))result.push(Object.assign({},controller.rows[i],{reviewIndex:i}));return result}
    function reasonOf(row){const c=row.choice>=0&&row.choice<row.candidates.length?row.candidates[row.choice]:null;return c&&c.reason?c.reason:(row.reason||"")}
    function statusColor(row){const s=row.section||"";return row.selected?"#5ed1fa":s==="error"?"#ffb36b":(s==="wrongArtist"||s==="notFound")?"#f3c98a":"#c7d0d8"}
    // "Escolher gravação" (V3 section 7): the requested artist, other versions/editions of that artist, homonymous profiles to
    // review and non-matching results, each under its own header; non-matching results always last.
    function versionEntries(candidates){const out=[];const groups=["requested","versions","homonyms","other"];let requested=0;
        for(let i=0;i<candidates.length;i++)if(candidates[i].requestedArtist)requested++;
        for(const g of groups){let header=false;for(let i=0;i<candidates.length;i++){const c=candidates[i];const cg=c.group||(c.requestedArtist?"requested":"other");if(cg!==g)continue;
            if(!header){out.push({header:g==="other"&&!requested?"Nenhuma gravação do artista pedido · resultados não correspondentes":groupTitle(g)});header=true}out.push(Object.assign({index:i},c))}}
        return out}
    function openEdit(index,row){editDialog.row=index;editArtist.text=row.artist;editTitle.text=row.title;editDialog.collapsed=false;editDialog.current=-1;if(controller.openSuggestions)controller.openSuggestions(index);editDialog.open()}
    function chooseReview(row,candidate,selected){const y=review.contentY;controller.choose(row,candidate,selected);Qt.callLater(()=>review.contentY=Math.min(y,Math.max(0,review.contentHeight-review.height)))}
    // Versão alternativa, ambígua ou de outro artista: a caixa abre a confirmação com o motivo em vez de incluir em silêncio.
    function needsConfirmation(row){const c=row.choice>=0&&row.choice<row.candidates.length?row.candidates[row.choice]:null;return !!c&&!row.selected&&!row.manual&&c.safe===false}
    function confirmChoice(index,row){const c=row.candidates[row.choice];confirmUnsafe.row=index;confirmUnsafe.choice=row.choice;confirmUnsafe.detail=c.title+" · "+c.artist+(c.album?"\n"+c.album+(c.year?" ("+c.year+")":""):"")+"\n\n"+(c.matchLabel||"")+(c.reason?": "+c.reason:"");confirmUnsafe.open()}
    signal authorizationRequested()
    signal localPlaylistRequested(string playlistId)
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(960,parent ? parent.width-32 : 900)
    height: Math.min(790,parent ? parent.height-32 : 740)
    modal: true
    title: "Text to Tonalify"
    closePolicy: controller.syncing||(controller.dirty&&step>0&&step<3) ? Popup.NoAutoClose : Popup.CloseOnEscape
    font.family:"Segoe UI";font.pixelSize:14
    palette.window: "#151719";palette.windowText:"#f5f5f5";palette.text: "#f5f5f5";palette.button:"#263440";palette.buttonText: "#f5f5f5";palette.base: "#22262a";palette.highlight:"#009bd6";palette.highlightedText:"#ffffff"
    background: Rectangle {color:"#151719";radius:18;border.color:"#343a42"}
    onClosed: if(!controller.syncing)controller.cancel()
    Connections {
        target:root.controller;ignoreUnknownSignals:true
        function onChanged(){
            if(root.opened&&root.step===1)root.refreshQuota()
            if(root.step===2&&!root.controller.busy&&root.controller.savedId)root.step=3
        }
    }
    function resume(id) {if(controller.loadSaved(id)){step=3;open()}}
    function fresh() {step=0;controller.refreshDrafts();open()}
    Shortcut {sequences:[StandardKey.Cancel];enabled:root.opened&&!exitDialog.opened&&!editDialog.opened&&root.closePolicy===Popup.NoAutoClose&&!root.controller.syncing;onActivated:root.requestExit("close")}
    ColumnLayout {
        anchors.fill: parent; spacing:14
        Label { text: step===0?"Sua próxima playlist começa com um texto":step===1?"Escolha as gravações certas":step===2?"Dê sua identidade à playlist":"Pronta para ouvir";color:"#ffffff";font.pixelSize:25;font.bold:true;Layout.fillWidth:true;wrapMode:Text.WordWrap }
        Label {text:"1 · Colar texto     2 · Revisar músicas     3 · Personalizar     4 · Salvar";color:"#86cce7";font.pixelSize:13}
        Rectangle {Layout.fillWidth:true;implicitHeight:notice.implicitHeight+22;color:"#202c35";radius:10
            Label {id:notice;objectName:"importNotice";anchors.fill:parent;anchors.margins:11;
                text:root.step===1&&root.quota.error ? root.quota.error.message :
                    root.step===1&&root.sawQuota&&!root.controller.busy&&root.controller.status.indexOf("Busca pausada")===0
                    ? "Você já pode tentar novamente." : root.controller.status || "Cole uma lista, setlist ou músicas copiadas de um show.";
                Accessible.name:root.step===1&&root.quota.spoken ? root.quota.spoken : text
                textFormat:Text.PlainText;wrapMode:Text.WordWrap;color:"#d7eaf3"}
        }
        ColumnLayout {visible:root.step===0;Layout.fillWidth:true;Layout.fillHeight:true
            // 0.20.0: o caminho de volta. Exportar playlists salvas (pessoais e da conta) em TXT ou CSV.
            RowLayout {Layout.fillWidth:true
                Label {text:"Já tem playlists salvas? Exporte em TXT (reimportável aqui) ou CSV completo.";color:"#a8b0b7";Layout.fillWidth:true;wrapMode:Text.WordWrap}
                Button {objectName:"exportSavedPlaylists";text:"Exportar playlists salvas…";onClicked:exportDialog.openWith([])}
            }
            ColumnLayout {objectName:"draftsPanel";visible:root.controller.drafts.length>0;Layout.fillWidth:true;spacing:6
                Label {text:"Continuar rascunho";color:"#ffffff";font.bold:true;font.pixelSize:16}
                Repeater {model:root.controller.drafts
                    Rectangle {required property var modelData;Layout.fillWidth:true;implicitHeight:54;radius:10;color:"#20262c"
                        RowLayout {anchors.fill:parent;anchors.margins:8;spacing:8
                            ColumnLayout {Layout.fillWidth:true;spacing:0
                                Label {text:modelData.name || "Rascunho sem nome";textFormat:Text.PlainText;color:modelData.recovery?"#f3c98a":"white";font.bold:true;elide:Text.ElideRight;Layout.fillWidth:true}
                                Label {text:modelData.total+" músicas · "+modelData.selected+" selecionadas · "+modelData.pending+" pendentes · "+String(modelData.updatedAt).replace("T"," ").slice(0,16);color:"#a8b0b7";font.pixelSize:12}
                            }
                            Button {objectName:"draftContinue";text:"Continuar";onClicked:if(root.controller.loadDraft(modelData.id)){root.step=1;root.filter="all"}}
                            Button {text:"Renomear";visible:!modelData.recovery;onClicked:{renameDialog.draft=modelData.id;renameField.text=modelData.name;renameDialog.open()}}
                            Button {text:"Excluir";onClicked:{deleteDraftDialog.draft=modelData.id;deleteDraftDialog.name=modelData.name;deleteDraftDialog.open()}}
                        }
                    }
                }
                Label {text:"Ou cole uma nova lista abaixo para criar outra playlist; os rascunhos acima não são alterados.";color:"#a8b0b7";font.pixelSize:12}
            }
            RowLayout {Layout.fillWidth:true
                ComboBox {id:format;model:["Automático / Artista — Música","Artista — Música","Música — Artista"];Layout.fillWidth:true}
                TextField {id:artist;placeholderText:"Artista padrão (opcional)";maximumLength:300;Layout.fillWidth:true}
            }
            ScrollView {Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                TextArea {id:sourceText;objectName:"playlistTextInput";placeholderText:"Nirvana - MTV Unplugged (Full Concert)\n0:00 About a Girl\n3:39 Come as You Are\n\nOu:\nVeruca Salt - Seether\nL7 - Shove";wrapMode:TextEdit.Wrap;selectByMouse:true;color:"#ffffff";font.pixelSize:16}
            }
            Label {text:"Timestamps e cabeçalhos são limpos automaticamente. A revisão aceita até 1.000 músicas; a playlist salva fica com até 500. Nenhuma alteração na conta nesta etapa.";color:"#a8b0b7";Layout.fillWidth:true;wrapMode:Text.WordWrap}
        }
        ColumnLayout {visible:root.step===1;Layout.fillWidth:true;Layout.fillHeight:true
            RowLayout {Layout.fillWidth:true
                Label {objectName:"reviewSummary";text:root.controller.summary.active+" ativas"+(root.controller.summary.replacedTotal?" ("+root.controller.summary.replacedTotal+" substituídas)":"")+" · "+root.controller.selectedCount+" selecionadas · "+root.missingCount()+" pendentes · "+root.sectionCount("ignored")+" ignoradas · a salvar: "+root.controller.summary.toSave;color:"#f5f5f5";Layout.fillWidth:true;wrapMode:Text.WordWrap}
                ComboBox {objectName:"sectionFilter";Layout.preferredWidth:300;enabled:!root.controller.busy;model:root.sections.map(s=>s.label+" ("+root.sectionCount(s.key)+")");currentIndex:Math.max(0,root.sections.findIndex(s=>s.key===root.filter));onActivated:index=>{root.filter=root.sections[index].key;review.positionViewAtBeginning()}}
                Button {objectName:"missingFilter";text:root.filter==="pending"?"Mostrar todas":"Só pendências ("+root.missingCount()+")";enabled:!root.controller.busy;onClicked:{root.filter=root.filter==="pending"?"all":"pending";review.positionViewAtBeginning()}}
                BusyIndicator {running:root.controller.busy;visible:running;implicitWidth:30;implicitHeight:30}
                Button {objectName:"searchPending";text:root.controller.busy?"Interromper busca":"Buscar pendentes";enabled:root.controller.busy||!root.quotaLocked;
                    onClicked:if(root.controller.busy)root.controller.cancel();else if(searchMode.currentIndex===1)root.controller.refine();else root.controller.search()}
            }
            RowLayout {Layout.fillWidth:true
                ComboBox {id:searchMode;objectName:"searchMode";model:["Busca rápida","Investigar pendências"];enabled:!root.controller.busy}
                Label {objectName:"modeHelp";Layout.preferredWidth:330;wrapMode:Text.WordWrap;color:"#d7eaf3";font.pixelSize:12
                    text:searchMode.currentIndex===1?"Tenta outras grafias do artista e do título; só depois confere a discografia. Resolve \"Aguardando investigação\".":"Uma consulta por música. O que não aparecer fica em \"Aguardando investigação\"."}
                Label {property var metrics:root.controller.searchMetrics||({})
                    Layout.fillWidth:true;wrapMode:Text.WordWrap;color:"#a8b0b7"
                    text:(metrics.requests_attempted||0)+" consultas · "+(metrics.fast_checked||0)+" verificadas na busca rápida · "+
                        (metrics.selected?((metrics.requests_attempted||0)/metrics.selected).toFixed(2):"—")+" por seleção · "+
                        (metrics.pending?((metrics.requests_attempted||0)/metrics.pending).toFixed(2):"—")+" por pendência"}
            }
            RowLayout {Layout.fillWidth:true
                Button {objectName:"addMoreSongs";text:"Adicionar mais músicas";enabled:!root.controller.busy;onClicked:{addText.text="";root.batchPreview={};addDialog.open()}}
                Button {objectName:"undoBatch";text:"Desfazer última importação";visible:root.controller.batches.length>1;enabled:!root.controller.busy;onClicked:root.controller.undoLastBatch()}
                Button {objectName:"saveDraftButton";text:"Salvar rascunho";enabled:!root.controller.busy&&root.controller.dirty;onClicked:root.controller.saveDraft()}
                Button {objectName:"downloadSearchLog";text:"Baixar log da busca…";enabled:!root.controller.busy&&!!root.controller.hasSearchLog;onClicked:{logFile.selectedFile=root.controller.searchLogFile();logFile.open()}
                    ToolTip.visible:hovered;ToolTip.delay:600;ToolTip.text:"Texto com as músicas não encontradas, os motivos e o que foi consultado"}
                Item {Layout.fillWidth:true}
            }
            Label {objectName:"overLimit";visible:text.length>0;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:"#f3c98a";text:root.controller.overLimit||""}
            Flow {visible:Object.keys(root.controller.pins).length>0;Layout.fillWidth:true;spacing:8
                Repeater {model:Object.keys(root.controller.pins)
                    Row {required property string modelData;spacing:4
                        Label {anchors.verticalCenter:parent.verticalCenter;textFormat:Text.PlainText;color:"#8ed7f2";font.pixelSize:12;text:"Perfil fixado: "+root.controller.pins[modelData].name+(root.controller.pins[modelData].album?" ("+root.controller.pins[modelData].album+")":"")}
                        ToolButton {objectName:"unpinProfile";text:"✕";enabled:!root.controller.busy;Accessible.name:"Soltar o perfil "+root.controller.pins[modelData].name;ToolTip.visible:hovered;ToolTip.text:"Soltar este perfil";onClicked:root.controller.unpinArtist(modelData)}
                    }
                }
            }
            Repeater {model:(root.controller.profileHints||[]).slice(0,3)
                Rectangle {required property var modelData;objectName:"profileHint";Layout.fillWidth:true;implicitHeight:hintRow.implicitHeight+12;radius:10;color:"#2b2a1c";border.color:"#6b5b2c"
                    RowLayout {id:hintRow;anchors.fill:parent;anchors.margins:6;spacing:8
                        Label {Layout.fillWidth:true;Layout.leftMargin:6;wrapMode:Text.WordWrap;textFormat:Text.PlainText;color:"#f3c98a"
                            text:"Os resultados de "+modelData.artist+" parecem ser do perfil "+modelData.name+" ("+modelData.lines+(modelData.lines===1?" música":" músicas")+" da lista). É o mesmo artista?"}
                        Button {objectName:"acceptProfile";text:"Sim, fixar nesta lista";enabled:!root.controller.busy;onClicked:root.controller.pinProfile(modelData.artist,modelData.id,modelData.name)}
                    }
                }
            }
            ListView {id:review;objectName:"reviewList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:8;model:root.reviewRows();cacheBuffer:180
                delegate: Rectangle {id:reviewCard;required property var modelData;required property int index;readonly property int sourceIndex:modelData.reviewIndex;opacity:modelData.section==="replaced"?0.55:1;readonly property var selectedTrack:modelData.choice>=0&&modelData.choice<modelData.candidates.length?modelData.candidates[modelData.choice]:({title:"",artist:"",album:"",image:""});width:review.width;height:176;color:index%2?"#1b2025":"#20262c";radius:10
                    ColumnLayout {anchors.fill:parent;anchors.margins:10;spacing:6
                        RowLayout {Layout.fillWidth:true
                            CheckBox {id:includeBox;objectName:"reviewInclude";checked:modelData.selected;enabled:!root.controller.syncing&&modelData.choice>=0
                                onClicked:{if(checked&&root.needsConfirmation(modelData)){checked=Qt.binding(()=>modelData.selected);root.confirmChoice(sourceIndex,modelData)}else root.chooseReview(sourceIndex,modelData.choice,checked)}
                                Accessible.name:root.needsConfirmation(modelData)?"Confirmar esta gravação (versão alternativa ou ambígua): "+modelData.title:"Incluir "+modelData.title
                                ToolTip.visible:hovered&&root.needsConfirmation(modelData);ToolTip.delay:400;ToolTip.text:"Confirmar esta gravação (versão alternativa ou ambígua)"}
                            Rectangle {width:56;height:56;radius:8;color:"#303842"
                                Image {id:reviewArt;anchors.fill:parent;source:reviewCard.selectedTrack.image || "";asynchronous:true;fillMode:Image.PreserveAspectCrop;sourceSize.width:112;sourceSize.height:112}
                                Label {anchors.centerIn:parent;visible:reviewArt.status!==Image.Ready;text:"♪";font.pixelSize:24;color:"#a8b0b7"}
                            }
                            ColumnLayout {Layout.fillWidth:true
                                Label {text:(sourceIndex+1)+". "+modelData.title;textFormat:Text.PlainText;elide:Text.ElideRight;color:"white";font.bold:true;Layout.fillWidth:true}
                                Label {text:modelData.artist+" • "+modelData.status+(modelData.replacementOf>0?" · substitui uma pendência":"")+(modelData.batchId&&modelData.batchId!=="b1"?" · "+modelData.batchId.replace("b","lote "):"");textFormat:Text.PlainText;color:root.statusColor(modelData);Layout.fillWidth:true;elide:Text.ElideRight}
                            }
                            ToolButton {text:"↑";enabled:!root.controller.busy&&sourceIndex>0;onClicked:root.controller.move(sourceIndex,-1);ToolTip.text:"Mover para cima";ToolTip.visible:hovered}
                            ToolButton {text:"↓";enabled:!root.controller.busy&&sourceIndex+1<root.controller.rows.length;onClicked:root.controller.move(sourceIndex,1);ToolTip.text:"Mover para baixo";ToolTip.visible:hovered}
                            Button {text:"Editar busca";enabled:!root.controller.busy;onClicked:root.openEdit(sourceIndex,modelData)}
                        }
                        RowLayout {Layout.fillWidth:true
                            ColumnLayout {Layout.fillWidth:true;Layout.leftMargin:66
                                Label {visible:!!selectedTrack.title;text:selectedTrack.title+" · "+selectedTrack.artist;textFormat:Text.PlainText;color:"white";Layout.fillWidth:true;elide:Text.ElideRight}
                                Label {visible:!!selectedTrack.album;text:selectedTrack.album;textFormat:Text.PlainText;color:"#a8b0b7";Layout.fillWidth:true;elide:Text.ElideRight}
                                Label {objectName:"reviewReason";visible:text.length>0;text:root.reasonOf(modelData);textFormat:Text.PlainText;color:"#9fb3c2";font.pixelSize:12;Layout.fillWidth:true;elide:Text.ElideRight;ToolTip.text:text;ToolTip.visible:reasonHover.hovered;HoverHandler{id:reasonHover}}
                            }
                            Button {text:"Gravações";enabled:!root.controller.syncing&&modelData.candidates.length>0;onClicked:{versionDialog.row=sourceIndex;versionDialog.currentChoice=modelData.choice;versionDialog.candidates=modelData.candidates;versionDialog.requested=modelData.artist;versionDialog.open()}}
                            Button {objectName:"reviewRetry";text:"Tentar de novo";visible:modelData.section!=="replaced"&&(modelData.manual||modelData.section==="error");enabled:!root.controller.busy&&!root.quotaLocked;onClicked:root.controller.retry(sourceIndex)}
                            Button {text:"Buscar profundamente";visible:!modelData.selected&&!modelData.manual&&modelData.section!=="replaced";
                                enabled:!root.controller.busy&&!root.quotaLocked;onClicked:{deepDialog.row=sourceIndex;deepDialog.artist=modelData.artist;deepDialog.open()}}
                            Button {objectName:"reviewIgnore";text:"Ignorar";visible:!modelData.ignored&&!modelData.manual&&modelData.section!=="replaced"&&modelData.section!=="error"&&modelData.section!=="notFound"&&modelData.section!=="wrongArtist";enabled:!root.controller.syncing;onClicked:root.controller.ignore(sourceIndex)}
                        }
                    }
                }
            }
            Label {text:"Encontradas e equivalentes comprovadas ficam marcadas. Versões alternativas, ambíguas e resultados de outros artistas ficam desmarcados; homônimos nunca contam como encontrados.";wrapMode:Text.WordWrap;color:"#a8b0b7";Layout.fillWidth:true}
        }
        ColumnLayout {visible:root.step===2;Layout.fillWidth:true;Layout.fillHeight:true;spacing:16
            ComboBox {id:importTarget;objectName:"importTargetPlaylist";textRole:"name";valueRole:"id";model:[{id:"",name:"Criar uma nova playlist"}].concat(root.playlistTargets);Layout.fillWidth:true}
            Label {visible:importTarget.currentIndex>0;text:"As músicas revisadas serão acrescentadas ao final da playlist escolhida. O conteúdo existente não será substituído; uma cópia local das adições fica neste aparelho.";color:"#8ed7f2";wrapMode:Text.WordWrap;Layout.fillWidth:true}
            TextField {id:playlistName;objectName:"importPlaylistName";placeholderText:"Nome da playlist";text:"Minha playlist de texto";maximumLength:100;Layout.fillWidth:true}
            TextArea {id:description;objectName:"importPlaylistDescription";placeholderText:"Descrição (opcional)";wrapMode:TextEdit.Wrap;Layout.fillWidth:true;Layout.preferredHeight:100;onTextChanged:if(text.length>300)text=text.slice(0,300)}
            RowLayout {Layout.fillWidth:true;spacing:18
                Image {source:root.controller.cover;sourceSize.width:240;sourceSize.height:240;fillMode:Image.PreserveAspectFit;Layout.preferredWidth:200;Layout.preferredHeight:200}
                ColumnLayout {Button {text:"Escolher capa…";onClicked:coverFile.open()}Button {text:"Remover capa";enabled:root.controller.cover.length>0;onClicked:root.controller.clearCover()}Label {text:"A capa fica no backup local. Para enviá-la ao Spotify pode ser necessário autorizar imagens.";color:"#a8b0b7";Layout.maximumWidth:400;wrapMode:Text.WordWrap}}
            }
            CheckBox {id:deduplicate;text:"Remover músicas repetidas";checked:false}
            Item {Layout.fillHeight:true}
        }
        ColumnLayout {visible:root.step===3;Layout.fillWidth:true;Layout.fillHeight:true;spacing:18
            RowLayout {Layout.fillWidth:true;spacing:18
                Image {source:root.controller.details.cover || "";sourceSize.width:220;sourceSize.height:220;fillMode:Image.PreserveAspectFit;Layout.preferredWidth:160;Layout.preferredHeight:160}
                ColumnLayout {Layout.fillWidth:true
                    Label {text:root.controller.details.name || "";textFormat:Text.PlainText;color:"white";font.pixelSize:25;font.bold:true;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                    Label {text:root.controller.details.description || "";textFormat:Text.PlainText;color:"#b2bcc5";wrapMode:Text.WordWrap;Layout.fillWidth:true}
                    Label {text:(root.controller.details.tracks || []).length+" músicas • salva neste aparelho";color:"#63d5ff"}
                }
            }
            Button {text:"Ouvir / abrir playlist local";enabled:!root.controller.busy;onClicked:{let id=root.controller.savedId;root.close();root.localPlaylistRequested(id)}}
            Label {text:root.controller.details.appendMode?"Adicionar à playlist Spotify existente":"Salvar também na conta Spotify?";font.pixelSize:21;font.bold:true;color:"white"}
            RowLayout {Layout.fillWidth:true
                ComboBox {id:visibility;objectName:"playlistProfileChoice";model:["Fora do meu perfil","No meu perfil"];visible:!root.controller.details.appendMode;enabled:!root.controller.busy&&!root.controller.details.spotifyId}
                Button {objectName:"playlistSendSpotify";text:root.controller.details.appendMode?"Adicionar músicas à playlist":root.controller.details.spotifyId?"Concluir / conferir envio":"Salvar também no Spotify";enabled:!root.controller.busy;onClicked:root.controller.sync(visibility.currentIndex===1)}
                BusyIndicator {running:root.controller.syncing;visible:running;implicitWidth:32;implicitHeight:32}
            }
            Label {objectName:"playlistPrivacyNote";visible:!root.controller.details.appendMode;color:"#a8b0b7";Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:"Pela API, o Spotify só decide se a playlist aparece no seu perfil. Para que ninguém a abra pelo link, deixe-a privada no app do Spotify (menu ⋯ da playlist → Tornar privada)."}
            Button {objectName:"playlistOpenSpotify";text:"Abrir no Spotify";visible:/^[A-Za-z0-9]{22}$/.test(root.controller.details.spotifyId||"");enabled:!root.controller.busy
                onClicked:{const id=root.controller.details.spotifyId;if(!Qt.openUrlExternally("spotify:playlist:"+id))Qt.openUrlExternally("https://open.spotify.com/playlist/"+id)}}
            Button {text:"Autorizar permissões do Spotify…";visible:root.controller.status.indexOf("Autorize")>=0;enabled:!root.controller.busy;onClicked:root.authorizationRequested()}
            Button {text:"Já conferi a conta; permitir nova criação…";visible:!!root.controller.details.cloudUncertain&&!root.controller.details.spotifyId;enabled:!root.controller.busy;onClicked:uncertain.open()}
            Label {text:"O envio é uma cópia. Você continua com a playlist local se estiver sem rede ou se a API recusar uma operação.";color:"#a8b0b7";Layout.fillWidth:true;wrapMode:Text.WordWrap}
            Item {Layout.fillHeight:true}
        }
        RowLayout {Layout.fillWidth:true
            Button {objectName:"playlistClose";text:root.step===3?"Concluir":"Fechar";enabled:!root.controller.syncing;onClicked:root.requestExit("close")}
            Item {Layout.fillWidth:true}
            Button {text:"Voltar";visible:root.step>0&&root.step<3;enabled:!root.controller.busy;onClicked:root.step--}
            Button {objectName:"playlistContinue";text:root.step===0?"Interpretar e buscar":root.step===1?"Personalizar":importTarget.currentIndex>0?"Salvar adições no Tonalify":"Salvar no Tonalify";visible:root.step<3;enabled:!root.controller.busy&&(root.step!==1||root.controller.selectedCount>0)
                onClicked:{if(root.step===0){if(root.controller.dirty&&root.controller.rows.length>0){root.exitAction="parse";exitDialog.open()}else root.startParse()}else if(root.step===1)root.step=2;else {root.controller.setTargetPlaylist(importTarget.currentIndex>0&&importTarget.currentIndex<=root.playlistTargets.length?root.playlistTargets[importTarget.currentIndex-1].id:"");if(root.controller.saveLocal(playlistName.text,description.text,deduplicate.checked)){if(!root.controller.busy)root.step=3}else if(root.controller.overLimit){root.filter="selected";root.step=1;review.positionViewAtBeginning()}}}
            }
        }
    }
    Dialog {id:deepDialog;parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Buscar profundamente"
        property int row:-1;property string artist:""
        contentItem:ColumnLayout {
            Label {Layout.preferredWidth:480;wrapMode:Text.WordWrap;text:"Comece pelas outras grafias: gasta pouco e resolve a maioria."}
            Button {objectName:"investigateLight";text:"Tentar outras grafias desta faixa (poucas consultas)";onClicked:{root.controller.investigate(deepDialog.row,false,false);deepDialog.close()}}
            Label {Layout.preferredWidth:480;wrapMode:Text.WordWrap;text:"Discografia completa: até 120 consultas novas por investigação. As páginas lidas podem atender outras referências do mesmo artista."}
            Button {text:"Investigar esta faixa";onClicked:{root.controller.investigate(deepDialog.row,false);deepDialog.close()}}
            Button {text:"Investigar todos os pendentes deste artista";enabled:!!deepDialog.artist;onClicked:{root.controller.investigate(deepDialog.row,true);deepDialog.close()}}
            Button {text:"Cancelar";onClicked:deepDialog.close()}
        }
    }
    FileDialog {id:logFile;objectName:"searchLogFile";title:"Salvar log da busca";fileMode:FileDialog.SaveFile;defaultSuffix:"txt";nameFilters:["Texto (*.txt)"];onAccepted:root.controller.saveSearchLog(selectedFile)}
    FileDialog {id:coverFile;title:"Capa da playlist";nameFilters:["Imagens (*.jpg *.jpeg *.png *.webp)"];onAccepted:root.controller.setCover(selectedFile)}
    Dialog {id:versionDialog;objectName:"versionDialog";property int row:-1;property int currentChoice:-1;property var candidates:[];property string requested:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Escolher gravação";width:Math.min(760,parent.width-32);height:Math.min(640,parent.height-48);standardButtons:Dialog.Close
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.text:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5"
        background:Rectangle{color:"#151719";radius:18;border.color:"#343a42"}
        ColumnLayout{anchors.fill:parent;spacing:10
            Label{text:"Gravações do artista pedido aparecem primeiro, com o motivo da classificação. Resultados de outros artistas ficam separados.";color:"#a8b0b7";wrapMode:Text.WordWrap;Layout.fillWidth:true}
            ListView{objectName:"versionList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:8;model:root.versionEntries(versionDialog.candidates)
                delegate:Rectangle{required property var modelData;readonly property bool isHeader:modelData.header!==undefined;width:ListView.view.width;height:isHeader?34:92;radius:10;color:isHeader?"transparent":modelData.index===versionDialog.currentChoice?"#29424d":"#20262c"
                    Label{visible:isHeader;anchors.verticalCenter:parent.verticalCenter;x:6;text:modelData.header || "";color:"#f3c98a";font.bold:true}
                    RowLayout{visible:!isHeader;anchors.fill:parent;anchors.margins:10;spacing:12
                        Rectangle{width:56;height:56;radius:8;color:"#303842"
                            Image{id:candidateArt;anchors.fill:parent;source:isHeader?"":(modelData.image || "");asynchronous:true;fillMode:Image.PreserveAspectCrop;sourceSize.width:112;sourceSize.height:112}
                            Label{anchors.centerIn:parent;visible:candidateArt.status!==Image.Ready;text:"♪";font.pixelSize:24;color:"#a8b0b7"}
                        }
                        ColumnLayout{Layout.fillWidth:true;spacing:1
                            Label{text:modelData.title || "";textFormat:Text.PlainText;color:"white";font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
                            Label{text:(modelData.artist || "")+(modelData.album?" · "+modelData.album:"");textFormat:Text.PlainText;color:"#8ed7f2";Layout.fillWidth:true;elide:Text.ElideRight}
                            Label{text:(modelData.matchLabel || "")+(modelData.reason?" · "+modelData.reason:"");textFormat:Text.PlainText;color:modelData.requestedArtist?"#a8b0b7":"#f3c98a";font.pixelSize:12;Layout.fillWidth:true;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight}
                        }
                        Label{visible:!isHeader&&modelData.index===versionDialog.currentChoice;text:"✓";font.pixelSize:24;color:"#63d5ff"}
                    }
                    MouseArea{enabled:!isHeader;anchors.fill:parent;cursorShape:Qt.PointingHandCursor
                        onClicked:{const g=modelData.group||(modelData.requestedArtist?"requested":"other");
                            if(g==="homonyms"){pinDialog.index=modelData.index;pinDialog.detail=modelData.title+" · "+modelData.artist+" · "+(modelData.album||"")+(modelData.year?" ("+modelData.year+")":"")+"\n\n"+(modelData.reason||"");pinDialog.open()}
                            else if(g==="other"){otherArtist.index=modelData.index;otherArtist.detail=modelData.title+" · "+modelData.artist+"\n\n"+(modelData.reason||"");otherArtist.open()}
                            else{root.chooseReview(versionDialog.row,modelData.index,true);versionDialog.close()}}}
                }
            }
        }
    }
    Dialog {id:otherArtist;objectName:"otherArtistDialog";property int index:-1;property string detail:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Usar resultado com outro nome de artista?"
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5"
        ColumnLayout{spacing:10
            Label{Layout.preferredWidth:520;wrapMode:Text.WordWrap;text:otherArtist.detail+"\n\nO nome é diferente do pedido ("+versionDialog.requested+"). Se for o mesmo artista com outro nome no Spotify, fixe o perfil para todas as músicas dele nesta lista."}
            Button{objectName:"otherPinForList";text:"É o mesmo artista: fixar para a lista";onClicked:{const row=versionDialog.row,index=otherArtist.index;root.chooseReview(row,index,true);root.controller.pinArtist(row,index);otherArtist.close();versionDialog.close()}}
            RowLayout{Button{objectName:"otherOnlyThis";text:"Usar só nesta música";onClicked:{root.chooseReview(versionDialog.row,otherArtist.index,true);otherArtist.close();versionDialog.close()}}
                Button{text:"Cancelar";onClicked:otherArtist.close()}}
        }
    }
    Dialog {id:confirmUnsafe;objectName:"confirmUnsafeDialog";property int row:-1;property int choice:-1;property string detail:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Confirmar esta gravação?"
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5"
        ColumnLayout{spacing:10
            Label{objectName:"confirmUnsafeText";Layout.preferredWidth:520;wrapMode:Text.WordWrap;textFormat:Text.PlainText;text:confirmUnsafe.detail}
            RowLayout{Button{objectName:"confirmUnsafeAccept";text:"Confirmar esta gravação";onClicked:{root.chooseReview(confirmUnsafe.row,confirmUnsafe.choice,true);confirmUnsafe.close()}}
                Button{text:"Cancelar";onClicked:confirmUnsafe.close()}}
        }
    }
    Dialog {id:pinDialog;objectName:"pinArtistDialog";property int index:-1;property string detail:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Cadastro homônimo no Spotify"
        ColumnLayout{spacing:10
            Label{Layout.preferredWidth:520;wrapMode:Text.WordWrap;text:pinDialog.detail+"\n\nUsar este cadastro só para esta música ou para todas as músicas de "+versionDialog.requested+" nesta lista? Você pode desfazer depois."}
            RowLayout{Button{objectName:"pinForList";text:"Fixar para a lista";onClicked:{root.chooseReview(versionDialog.row,pinDialog.index,true);root.controller.pinArtist(versionDialog.row,pinDialog.index);pinDialog.close();versionDialog.close()}}
                Button{text:"Só esta música";onClicked:{root.chooseReview(versionDialog.row,pinDialog.index,true);pinDialog.close();versionDialog.close()}}
                Button{text:"Cancelar";onClicked:pinDialog.close()}}
        }
    }
    // V3.1 13.1: exactly three actions; tapping outside or Esc never discards.
    Dialog {id:exitDialog;objectName:"exitDraftDialog";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;closePolicy:Popup.NoAutoClose;title:root.exitAction==="parse"?"Trocar a lista em revisão?":"Sair da criação da playlist?"
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5"
        ColumnLayout{spacing:12
            Label{Layout.preferredWidth:520;wrapMode:Text.WordWrap;text:"Você pode salvar um rascunho e continuar depois. As músicas, escolhas e pendências serão mantidas."}
            RowLayout{spacing:8
                Button{objectName:"exitSaveDraft";text:"Salvar rascunho e sair";onClicked:{if(root.controller.saveDraft()){exitDialog.close();root.proceed()}}}
                Button{objectName:"exitDiscard";text:"Sair sem salvar";onClicked:{root.controller.discardChanges();exitDialog.close();root.proceed()}}
                Button{objectName:"exitKeepEditing";text:"Continuar editando";highlighted:true;onClicked:exitDialog.close()}
            }
            Label{visible:root.controller.status.indexOf("Não foi possível salvar")>=0||root.controller.status.indexOf("não pôde ser conferido")>=0;text:root.controller.status;color:"#ffb36b";wrapMode:Text.WordWrap;Layout.preferredWidth:520}
        }
    }
    Dialog {id:addDialog;objectName:"addSongsDialog";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Adicionar mais músicas a esta playlist";width:Math.min(720,parent.width-32);height:Math.min(640,parent.height-48)
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.text:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5";palette.base:"#22262a"
        background:Rectangle{color:"#151719";radius:18;border.color:"#343a42"}
        ColumnLayout{anchors.fill:parent;spacing:8
            Label{text:"Mesmo formato da lista inicial (Artista - Música). As músicas já revisadas, escolhas e capa ficam como estão.";color:"#a8b0b7";wrapMode:Text.WordWrap;Layout.fillWidth:true}
            ComboBox{id:addMode;objectName:"addMode";model:["Adicionar ao final (o total cresce)","Substituir pendentes (mantém o total)"];Layout.fillWidth:true;onActivated:root.batchPreview=({})}
            ScrollView{Layout.fillWidth:true;Layout.preferredHeight:150;clip:true
                TextArea{id:addText;objectName:"addSongsText";placeholderText:"Artista - Música\nArtista - Música";wrapMode:TextEdit.Wrap;color:"white";onTextChanged:root.batchPreview=({})}}
            Button{objectName:"addPreview";text:"Conferir lista";enabled:addText.text.trim().length>0;onClicked:root.batchPreview=root.controller.previewBatch(addText.text,format.currentIndex,artist.text)}
            Label{objectName:"addPreviewText";visible:root.batchPreview.count!==undefined||root.batchPreview.error!==undefined;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:"#d7eaf3"
                text:root.batchPreview.error?root.batchPreview.error:(root.batchPreview.count||0)+" referência(s) reconhecida(s) · "+(root.batchPreview.newCount||0)+" nova(s) · "+((root.batchPreview.duplicates||[]).length)+" já está(ão) na lista"+(root.batchPreview.repeatedList?" · esta mesma lista já foi adicionada":"")
                    +((root.batchPreview.duplicates||[]).length?"\nJá na lista: "+root.batchPreview.duplicates.map(d=>d.artist+" - "+d.title+" (linha "+d.existingRow+")").join("; "):"")}
            ListView{id:pendingList;visible:addMode.currentIndex===1&&(root.batchPreview.pending||[]).length>0;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:root.batchPreview.pending||[]
                property var chosen:({})
                delegate:CheckBox{required property var modelData;required property int index;width:ListView.view.width;text:modelData.artist+" - "+modelData.title+" ("+modelData.section+")";checked:index<(root.batchPreview.newCount||0);
                    onCheckedChanged:{const c=Object.assign({},pendingList.chosen);c[modelData.requestId]=checked;pendingList.chosen=c}Component.onCompleted:{const c=Object.assign({},pendingList.chosen);c[modelData.requestId]=checked;pendingList.chosen=c}}}
            Item{visible:!pendingList.visible;Layout.fillHeight:true}
            CheckBox{id:includeDuplicates;objectName:"addIncludeDuplicates";visible:((root.batchPreview.duplicates||[]).length>0)||!!root.batchPreview.repeatedList;text:"Adicionar mesmo assim (repetições intencionais)";checked:false}
            RowLayout{Item{Layout.fillWidth:true}
                Button{text:"Cancelar";onClicked:addDialog.close()}
                Button{objectName:"addConfirm";text:"Adicionar à playlist atual";enabled:root.batchPreview.count>0&&!root.controller.busy
                    onClicked:{const ids=[];if(addMode.currentIndex===1)for(const p of (root.batchPreview.pending||[]))if(pendingList.chosen[p.requestId])ids.push(p.requestId);
                        if(root.controller.addBatch(addText.text,format.currentIndex,artist.text,addMode.currentIndex===1?"replace":"add",ids,includeDuplicates.checked)){addDialog.close();root.filter="batch"}}}
            }
        }
    }
    Dialog {id:renameDialog;property string draft:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Renomear rascunho";standardButtons:Dialog.Ok|Dialog.Cancel
        TextField{id:renameField;maximumLength:100;width:420}
        onAccepted:root.controller.renameDraft(draft,renameField.text)
    }
    Dialog {id:deleteDraftDialog;objectName:"deleteDraftDialog";property string draft:"";property string name:"";parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Excluir rascunho?";standardButtons:Dialog.Yes|Dialog.Cancel
        Label{width:420;wrapMode:Text.WordWrap;text:"\""+deleteDraftDialog.name+"\" será apagado deste computador. Os outros rascunhos e as playlists já salvas não são afetados."}
        onAccepted:root.controller.deleteDraft(draft)
    }
    // Sugestões: primeiro o que a lista já carregou; o Spotify só entra com pouca opção, 400 ms depois de digitar (núcleo SearchSuggest).
    Dialog {id:editDialog;objectName:"editSearchDialog";property int row:-1;property bool collapsed:false;property int current:-1
        readonly property var options:collapsed?[]:(root.controller.suggestions||[])
        onOptionsChanged:if(current>=options.length)current=-1
        parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Corrigir busca";width:Math.min(680,parent.width-32);height:Math.min(620,parent.height-48)
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.text:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5";palette.base:"#22262a"
        background:Rectangle{color:"#151719";radius:18;border.color:"#343a42"}
        onOpened:{editTitle.forceActiveFocus();editTitle.selectAll()}
        onClosed:if(root.controller.closeSuggestions)root.controller.closeSuggestions()
        function typed(artistField,value){collapsed=false;current=-1;if(root.controller.typeSuggestion)root.controller.typeSuggestion(artistField,value)}
        function pick(option){if(!option)return;
            if(option.kind==="artist"){editArtist.text=option.title;current=-1;root.controller.useArtistSuggestion(option.id,option.title,editTitle.text);editTitle.forceActiveFocus();return}
            if(option.caution){suggestionConfirm.option=option;suggestionConfirm.open()}else use(option)}
        function use(option){const y=review.contentY;if(root.controller.chooseSuggestion(option.uri)){close();Qt.callLater(()=>review.contentY=Math.min(y,Math.max(0,review.contentHeight-review.height)))}}
        function save(search){if(!editTitle.text.trim())return;const at=row,a=editArtist.text,t=editTitle.text;close();if(search)root.controller.editAndSearch(at,a,t);else root.controller.edit(at,a,t)}
        function step(delta,event){if(!options.length){event.accepted=false;return}current=Math.max(-1,Math.min(options.length-1,current+delta));if(current>=0)suggestionList.positionViewAtIndex(current,ListView.Contain)}
        function commit(){if(current>=0)pick(options[current]);else save(true)}
        function closeList(event){if(options.length){collapsed=true;current=-1}else event.accepted=false}
        ColumnLayout {anchors.fill:parent;spacing:8
            TextField {id:editArtist;objectName:"editArtist";placeholderText:"Artista";maximumLength:300;Layout.fillWidth:true;selectByMouse:true;Accessible.name:"Artista"
                onTextEdited:editDialog.typed(true,text);Keys.onDownPressed:event=>editDialog.step(1,event);Keys.onUpPressed:event=>editDialog.step(-1,event);Keys.onEscapePressed:event=>editDialog.closeList(event);onAccepted:editDialog.commit()}
            TextField {id:editTitle;objectName:"editTitle";placeholderText:"Música";maximumLength:300;Layout.fillWidth:true;selectByMouse:true;Accessible.name:"Música"
                onTextEdited:editDialog.typed(false,text);Keys.onDownPressed:event=>editDialog.step(1,event);Keys.onUpPressed:event=>editDialog.step(-1,event);Keys.onEscapePressed:event=>editDialog.closeList(event);onAccepted:editDialog.commit()}
            RowLayout {Layout.fillWidth:true
                Label {objectName:"suggestionStatus";Layout.fillWidth:true;wrapMode:Text.WordWrap;textFormat:Text.PlainText;color:"#a8b0b7";font.pixelSize:12;text:root.controller.suggestionStatus||"Escolha uma gravação já carregada ou digite para ver outras."}
                Button {objectName:"suggestionAsk";text:"Buscar no Spotify";enabled:!root.quota.error&&(editTitle.text.trim().length>1||editArtist.text.trim().length>1);onClicked:{editDialog.collapsed=false;root.controller.askSuggestions()}
                    ToolTip.visible:hovered;ToolTip.delay:400;ToolTip.text:"Uma consulta com o texto digitado"}
            }
            ListView {id:suggestionList;objectName:"suggestionList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:4;model:editDialog.options
                ScrollBar.vertical:ScrollBar {}
                delegate:Rectangle {required property var modelData;required property int index;width:ListView.view.width;height:58;radius:10
                    color:index===editDialog.current?"#29424d":suggestionMouse.containsMouse?"#252d34":"#20262c";border.width:index===editDialog.current?1:0;border.color:"#63d5ff"
                    Accessible.role:Accessible.ListItem;Accessible.name:modelData.title+(modelData.artist?", "+modelData.artist:"")+", "+modelData.detail+(modelData.note?", "+modelData.note:"")
                    RowLayout {anchors.fill:parent;anchors.margins:8;spacing:10
                        Rectangle {visible:modelData.kind==="track";width:42;height:42;radius:6;color:"#303842"
                            Image {id:suggestionArt;anchors.fill:parent;source:modelData.image||"";asynchronous:true;fillMode:Image.PreserveAspectCrop;sourceSize.width:84;sourceSize.height:84}
                            Label {anchors.centerIn:parent;visible:suggestionArt.status!==Image.Ready;text:"♪";font.pixelSize:18;color:"#a8b0b7"}
                        }
                        ColumnLayout {Layout.fillWidth:true;spacing:0
                            Label {text:modelData.title+(modelData.artist?" · "+modelData.artist:"");textFormat:Text.PlainText;color:"white";font.bold:true;elide:Text.ElideRight;Layout.fillWidth:true}
                            Label {text:modelData.detail+(modelData.note?" · "+modelData.note:"");textFormat:Text.PlainText;color:modelData.caution?"#f3c98a":"#a8b0b7";font.pixelSize:12;elide:Text.ElideRight;Layout.fillWidth:true}
                        }
                    }
                    MouseArea {id:suggestionMouse;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor;onClicked:editDialog.pick(modelData)}
                }
            }
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:"#a8b0b7";font.pixelSize:12;text:"Escolher uma gravação da lista não faz outra busca. Se só corrigir o texto, salve e busque."}
            RowLayout {Layout.fillWidth:true
                Button {text:"Cancelar";onClicked:editDialog.close()}
                Item {Layout.fillWidth:true}
                Button {objectName:"editSaveOnly";text:"Salvar sem buscar";enabled:editTitle.text.trim().length>0;onClicked:editDialog.save(false)}
                Button {objectName:"editSaveSearch";text:"Salvar e buscar esta faixa";enabled:editTitle.text.trim().length>0&&!root.quotaLocked;onClicked:editDialog.save(true)}
            }
        }
    }
    Dialog {id:suggestionConfirm;objectName:"suggestionConfirmDialog";property var option:({});parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Usar esta gravação?"
        palette.window:"#151719";palette.windowText:"#f5f5f5";palette.button:"#263440";palette.buttonText:"#f5f5f5"
        ColumnLayout{spacing:10
            Label{Layout.preferredWidth:480;wrapMode:Text.WordWrap;textFormat:Text.PlainText;text:(suggestionConfirm.option.title||"")+" · "+(suggestionConfirm.option.artist||"")+"\n"+(suggestionConfirm.option.detail||"")+"\n\n"+(suggestionConfirm.option.caution||"")}
            RowLayout{Button{objectName:"suggestionConfirmUse";text:"Usar esta gravação";onClicked:{const o=suggestionConfirm.option;suggestionConfirm.close();editDialog.use(o)}}
                Button{text:"Cancelar";onClicked:suggestionConfirm.close()}}
        }
    }
    Dialog {id:uncertain;parent:Overlay.overlay;anchors.centerIn:parent;modal:true;title:"Você conferiu sua Biblioteca Spotify?";standardButtons:Dialog.Yes|Dialog.No
        Label {text:"A resposta anterior pode ter se perdido depois da criação. Só continue se conferiu a conta e deseja permitir uma nova playlist.";width:480;wrapMode:Text.WordWrap}
        onAccepted:root.controller.acknowledgeUncertainCreate()
    }
    PlaylistExportDialog { id: exportDialog }
}
