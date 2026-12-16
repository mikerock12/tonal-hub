import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQml.Models
import "LyricView.js" as LyricView

Dialog {
    id: panel
    Virada {
        parent: panel.contentItem
        anchors.fill: parent
        z: 100
        armed: panel.visible && tabs.currentIndex===2 && (panel.tone.id==="virada" || panel.tone.id==="natal")
               && typeof livingScene!=="undefined" && !!livingScene && livingScene.decorationsAnimated
               && !livingScene.previewActive
        christmas: panel.tone.id==="natal"
        musicVolume: panel.playing ? (panel.transportPlayer ? panel.transportPlayer.volume : panel.localEffectVolume) : 0
    }
    property int localEffectVolume: 0
    required property var controller
    required property var audioEngine
    property var mixController:null
    // Tema do player (App.theme.current no Tonalify). Sem tema, usa as cores originais.
    property var themeTokens:null
    readonly property var tone:themeTokens&&themeTokens.seek?themeTokens:({panel:"#141517",card:"#20252d",text:"#f5f5f5",textSecondary:"#a5a8ad",accent:"#009bd6",accentText:"#00b3ef",accentDeep:"#263440",divider:"#303237",seek:{height:4,activeHeight:6,track:"#404040",fill:["#009bd6","#009bd6"],activeFill:["#00b3ef","#00b3ef"],thumb:"#f5f5f5",thumbBorder:"#f5f5f5",thumbSize:14,thumbShape:"circle",thumbAlways:true,glow:false}})
    property var transportPlayer:null
    property var songQueueSource:[]
    property var queuedRows:[]
    property bool queueEdited:false
    property string queueAnchor:""
    property bool queueLoading:false
    property bool pendingRemix:false
    property bool pendingShake:false
    property string queueNotice:""
    function queueRows(){return transportPlayer ? transportPlayer.queue.map(t=>({provider:"Spotify",id:t.uri,uri:t.uri,title:t.name,artist:t.artists,artistId:t.artistId||"",album:t.album||"",albumId:t.albumId||"",year:t.year||0,image:t.coverUrl,durationMs:t.durationMs})) : []}
    function committedQueue(){return mixController&&typeof mixController.queueFor==="function"?mixController.queueFor(controller.current.uri||""):[]}
    function syncQueueModes(){if(mixController&&typeof mixController.discoveryEnabled!=="undefined"){discoveryPlayback=mixController.discoveryEnabled;randomPlayback=mixController.randomEnabled}}
    function changeSongMode(mode){if(!queueDialog.visible){syncQueueModes();queueEdited=false;songQueueSource=[];queuedRows=[]}if(mode===1)randomPlayback=!randomPlayback;if(mode===2)discoveryPlayback=!discoveryPlayback;remixSong(mode===0)}
    function openQueue(){syncQueueModes();pendingRemix=false;queueEdited=false;queueNotice="";queueAnchor=controller.current.uri || "";let committed=committedQueue();songQueueSource=committed.length?committed:[controller.current].concat(queueRows());queuedRows=songQueueSource;queueDialog.open();if(transportPlayer&&!committed.length){queueLoading=true;transportPlayer.refreshQueue()}}
    function remixSong(shake){
        if(!mixController)return
        mixController.cancel();queueNotice="";queueDialog.open()
        if(!queueEdited||!songQueueSource.length||queueAnchor!==(controller.current.uri || "")){
            queueAnchor=controller.current.uri || "";queueEdited=true;queuedRows=[]
            let committed=committedQueue();if(committed.length){songQueueSource=committed;prepareSongMix(shake);return}
            if(transportPlayer){pendingRemix=true;pendingShake=shake;queueLoading=true;transportPlayer.refreshQueue();return}
            songQueueSource=[controller.current]
        }
        prepareSongMix(shake)
    }
    readonly property bool quickModes:!!mixController&&!!transportPlayer&&controller.current.provider==="Spotify"
    function formatClock(ms){const s=Math.max(0,Math.floor((ms||0)/1000));return Math.floor(s/60)+":"+(s%60<10?"0":"")+(s%60)}
    function formatDurationPt(ms){const mins=Math.max(0,Math.round((ms||0)/60000));if(mins>=60){const h=Math.floor(mins/60),m=mins%60;return m>0?(h+"h "+m+"min"):(h+"h");}return mins+" min";}
    function membersByStatus(target){const list=(panel.controller.artistNotes||{}).members||[];return list.filter(m=>(m.memberStatus||(m.current?"active":"former"))===target)}
    // Botões ao lado da barra: aplicam o modo direto na fila atual, a partir da
    // música que toca. A fila vem do mix aplicado ou do Spotify.
    property var pendingQuick:null
    function applySongMode(mode){
        if(!quickModes)return
        let random=mixController.randomEnabled,discovery=mixController.discoveryEnabled
        if(mode===1)random=!random
        if(mode===2)discovery=!discovery
        notice=""
        const committed=committedQueue()
        if(committed.length>1){mixController.applyModes(committed,mode===0,random,discovery);return}
        pendingQuick={shake:mode===0,random:random,discovery:discovery,anchor:controller.current.uri||""}
        transportPlayer.refreshQueue()
    }
    function prepareSongMix(shake){
        let source=(queuedRows.length?queuedRows:songQueueSource).slice();if(shake&&mixController&&source.length>2){let rest=source.slice(1);source=[source[0]].concat(mixController.order(rest.length,Math.floor(Math.random()*2147483647)).map(i=>rest[i]))}
        queueEdited=true;mixController.preview(source,0,randomPlayback,discoveryPlayback,false)
    }
    Connections{target:panel.transportPlayer;ignoreUnknownSignals:true;function onQueueRefreshFinished(status){
        if(panel.pendingQuick){
            const m=panel.pendingQuick;panel.pendingQuick=null
            if(m.anchor!==(panel.controller.current.uri||"")){panel.notice="A música mudou. Use o modo de novo.";return}
            if(status!==200){panel.notice="Não foi possível carregar a fila (Spotify HTTP "+status+").";return}
            if(panel.transportPlayer.queuePartial){panel.notice=qsTr("A fila é parcial. O modo precisa da ordem completa.");return}
            const rows=[panel.controller.current].concat(panel.queueRows())
            if(rows.length<2){panel.notice="A fila só tem a música atual. Abra um álbum ou playlist e toque a seleção.";return}
            panel.mixController.applyModes(rows,m.shake,m.random,m.discovery);return
        }
        if(!panel.queueLoading)return
        panel.queueLoading=false
        if(!queueDialog.visible||panel.queueAnchor!==(panel.controller.current.uri||"")){panel.pendingRemix=false;panel.queueNotice="A música mudou. Prepare a fila novamente.";return}
        if(status!==200){panel.pendingRemix=false;panel.queueNotice="Não foi possível carregar a fila (Spotify HTTP "+status+"). Tente novamente.";panel.queueEdited=false;return}
        panel.songQueueSource=[panel.controller.current].concat(panel.queueRows())
        if(panel.transportPlayer.queuePartial){panel.pendingRemix=false;panel.queueEdited=false;panel.queuedRows=panel.songQueueSource;panel.queueNotice=qsTr("A fila é parcial. A edição requer a ordem completa.");return}
        if(panel.pendingRemix){panel.pendingRemix=false;panel.prepareSongMix(panel.pendingShake)}else panel.queuedRows=panel.songQueueSource
    }}
    onClosed: {if(pagedLibrary)controller.cancelLibraryPage();pendingRemix=false;queueLoading=false;if(typeof controller.cancelArtistNotes==="function")controller.cancelArtistNotes()}
    Connections{target:panel.controller;function onCurrentChanged(){if(panel.queueLoading&&panel.queueAnchor!==(panel.controller.current.uri||"")){panel.pendingRemix=false;panel.queueLoading=false;panel.queueNotice="A música mudou. Prepare a fila novamente."}}}
    Connections{target:panel.mixController;ignoreUnknownSignals:true;function onPreviewReady(){if(panel.queueEdited&&!panel.mixController.busy)panel.queuedRows=panel.mixController.previewQueue}}

    property bool listShaken:false
    property bool randomPlayback:false
    property bool discoveryPlayback:false
    property int mixSeed:Math.floor(Math.random()*2147483647)
    property bool textPlaylistAvailable:false
    signal textPlaylistRequested()
    signal homeRequested()
    // Tonalify (0.23.2): a aba Letras abre a página de letra do próprio player, sem um
    // segundo player flutuante. O IndieTonal continua usando a página da música daqui.
    property bool externalLyrics:false
    signal lyricsRequested()
    signal jamRequested()
    signal textPlaylistResume(string id)
    property int position: 0
    property bool playing: false
    property int revision: 0
    property string selectedPlaylist: ""
    property var displayTracks: []
    readonly property bool pagedLibrary:typeof controller.requestLibraryPage==="function"
    property bool allLibrary:false
    property string libraryAfter:""
    property string libraryNext:""
    property var libraryPrevious:[]
    property int libraryTotal:0
    property bool libraryLoading:false
    function selectLibrary(id){
        if(pagedLibrary)controller.cancelLibraryPage()
        drillTracks=null
        allLibrary=id==="@all"
        selectedPlaylist=allLibrary?"":id
        if(pagedLibrary)reloadLibrary(true)
        else refresh()
    }
    function reloadLibrary(reset){
        if(!pagedLibrary || drillTracks!==null || tabs.currentIndex!==0)return
        if(reset){
            libraryAfter="";libraryNext="";libraryPrevious=[];displayTracks=[]
        }
        libraryLoading=true
        controller.requestLibraryPage(libraryAfter,librarySearch.text,selectedPlaylist,!allLibrary&&!selectedPlaylist,
                                      listShaken&&!allLibrary,mixSeed)
    }
    function advanceLibrary(){
        if(!libraryNext.length)return
        libraryPrevious=libraryPrevious.concat([libraryAfter])
        libraryAfter=libraryNext
        saved.positionViewAtBeginning()
        reloadLibrary(false)
    }
    function rewindLibrary(){
        if(!libraryPrevious.length)return
        libraryAfter=libraryPrevious[libraryPrevious.length-1]
        libraryPrevious=libraryPrevious.slice(0,-1)
        saved.positionViewAtBeginning()
        reloadLibrary(false)
    }
    property var drillTracks: null
    property var stats: ({rows:[],recommendations:[]})
    property string notice: ""
    property string lyricTrack: ""
    property string translatedTrack: ""
    // 0.24.0: o modo da letra é do controlador (salvo e compartilhado); traduz só fora do original.
    readonly property string lyricMode: controller.lyricViewMode || "original"
    readonly property bool autoTranslation: lyricMode !== "original"
    property alias section: tabs.currentIndex
    function ensureLyrics() {
        if (!visible || tabs.currentIndex!==2 || !controller.current.title) return
        const track=controller.current.provider+"|"+(controller.current.id || controller.current.uri)
        if(lyricTrack!==track){lyricTrack=track;translatedTrack="";if(!controller.lines.length&&!controller.busy)controller.fetchLyrics()}
        if(autoTranslation&&!controller.busy&&controller.lines.length&&translatedTrack!==track){translatedTrack=track;controller.translate("auto")}
    }
    function openLyricsTab(){if(externalLyrics){lyricsRequested();close();return}tabs.currentIndex=2;songPages.positionViewAtIndex(1,ListView.Beginning)}
    function showSong(){tabs.currentIndex=2;songPages.positionViewAtIndex(0,ListView.Beginning);open();ensureLyrics()}
    property bool followLyrics: true
    property int highlighted: -1
    property real phase: 0
    signal discover(string artist)
    signal artistRequested(string artistId)
    signal albumRequested(string albumId)
    signal togglePlayback()
    signal previousRequested()
    signal nextRequested()
    parent: Overlay.overlay
    width: Math.min(1120,parent ? parent.width-32 : 1000)
    height: Math.min(800,parent ? parent.height-90 : 700)
    x: parent ? (parent.width-width)/2 : 0
    y:72
    modal: false
    title: "Sua música"
    palette.window:tone.panel;palette.windowText:tone.text;palette.text:tone.text;palette.base:tone.card;palette.button:tone.accentDeep;palette.buttonText:tone.text;palette.highlight:tone.accent;palette.light:Qt.rgba(1,1,1,0.12);palette.midlight:Qt.rgba(1,1,1,0.2)
    standardButtons: Dialog.NoButton
    background: Rectangle { color: panel.tone.panel; radius: 18; border.color: panel.tone.divider
        MouseArea {objectName:"songPanelEdgeGuard";anchors.fill:parent;acceptedButtons:Qt.AllButtons;onWheel:wheel=>wheel.accepted=true} }
    function playSelection(index){
        if(pagedLibrary&&allLibrary&&drillTracks===null){
            if(mixController)mixController.play([displayTracks[index]],0,false,false,false)
            else controller.play([displayTracks[index]],0)
        }else if(pagedLibrary && drillTracks===null){
            controller.requestLibraryQueue(selectedPlaylist,displayTracks[index].libraryPosition,listShaken,mixSeed)
        }else if(mixController)mixController.play(displayTracks,index,randomPlayback,discoveryPlayback,false)
        else controller.play(displayTracks,index)
    }
    function refresh(refreshLibrary) {
        revision++
        if(typeof controller.requestStatistics==="function"){controller.requestStatistics(period.currentIndex<0?7:period.currentValue,dimension.currentValue || "artists");stats=controller.statisticsReport}
        else stats=controller.statistics(period.currentIndex<0?7:period.currentValue,dimension.currentValue || "artists")
        if(pagedLibrary&&drillTracks===null){if(refreshLibrary!==false)reloadLibrary(false);return}
        displayTracks=drillTracks!==null ? drillTracks : selectedPlaylist ? controller.playlistTracks(selectedPlaylist) : controller.favorites
        if(listShaken&&mixController){let original=displayTracks;displayTracks=mixController.order(original.length,mixSeed).map(i=>original[i])}
    }
    onOpened: {syncQueueModes();refresh();controller.refreshMetadata();ensureLyrics()}
    onPositionChanged: {
        const found=controller.lineAt(position)
        highlighted=found
        if(followLyrics && found>=0) lyrics.positionViewAtIndex(found,ListView.Center)
    }
    Timer {id:libraryRefreshDelay;interval:150;onTriggered:panel.reloadLibrary(false)}
    Connections {
        target: panel.controller
        ignoreUnknownSignals:true
        function onLibraryPageReady(rows,next,total){
            if(!panel.visible||tabs.currentIndex!==0||panel.drillTracks!==null)return
            panel.displayTracks=rows
            panel.libraryNext=next
            panel.libraryTotal=total
            panel.libraryLoading=false
        }
        function onLibraryQueueReady(rows){
            if(!panel.visible||tabs.currentIndex!==0||!rows.length)return
            if(panel.mixController){
                panel.mixController.play(rows,0,panel.randomPlayback,panel.discoveryPlayback,false)
            }else panel.controller.play(rows,0)
        }
        function onStatisticsChanged(){if(panel.visible)panel.stats=panel.controller.statisticsReport}
        function onLibraryChanged(){if(panel.visible)libraryRefreshDelay.restart()}
        function onChanged(){if(panel.visible){panel.refresh(false);if(panel.audioEngine)panel.audioEngine.visualizerActive=tabs.currentIndex===2&&songPages.currentIndex===1&&(panel.controller.background==="Ondas"||panel.controller.background==="Espectro")}}
        function onLyricsChanged(){lyrics.model=panel.controller.lines;Qt.callLater(panel.ensureLyrics)}
        function onCurrentChanged(){Qt.callLater(panel.ensureLyrics);if(panel.visible&&songPages.currentIndex===2&&typeof panel.controller.loadArtistNotes==="function")panel.controller.loadArtistNotes()}
        function onMessage(text){panel.notice=text}
    }
    onVisibleChanged: if(audioEngine) audioEngine.visualizerActive=visible && tabs.currentIndex===2 && songPages.currentIndex===1 && (controller.background==="Ondas" || controller.background==="Espectro")
    Rectangle {
        objectName:"songPanelBody";anchors.fill:parent;color:panel.tone.panel
        // O painel não é modal: um clique numa área sem controle (capa, cenário, margens)
        // não pode atravessar e acionar o que está atrás, como os álbuns do início.
        MouseArea {objectName:"songPanelClickGuard";anchors.fill:parent;z:-1;acceptedButtons:Qt.AllButtons;preventStealing:false;onWheel:wheel=>wheel.accepted=true}
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Label { text: panel.controller.current.title || "Escolha uma música no player"; textFormat: Text.PlainText; font.pixelSize: 20; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            ActionIcon { accentInk:panel.tone.accent;symbol:"heart";filled:{panel.revision;return panel.controller.liked(panel.controller.current)} description:filled?"Remover das favoritas":"Favoritar música"; enabled: !!panel.controller.current.title; onClicked: panel.controller.favorite(panel.controller.current) }
            ActionIcon { accentInk:panel.tone.accent;symbol:"plus";description:"Adicionar à playlist"; enabled: !!panel.controller.current.title; onClicked: addMenu.open() }
            ActionIcon {accentInk:panel.tone.accent;symbol:"share";description:"Compartilhar música";visible:panel.controller.current.provider==="Spotify";onClicked:shareSong.present(panel.controller.current)}

            ActionIcon {objectName:"songHomeButton";accentInk:panel.tone.accent;symbol:"home";description:"Ir para o início";visible:tabs.currentIndex===2;onClicked:{panel.homeRequested();panel.close()}}
            ActionIcon {objectName:"musicPanelClose";accentInk:panel.tone.accent;symbol:"close";description:"Fechar";onClicked:panel.close()}
            Menu { id: addMenu; Repeater { model: panel.controller.playlists; MenuItem { required property var modelData; text: modelData.name; onTriggered: panel.controller.addToPlaylist(modelData.id,panel.controller.current) } } MenuItem { text: "Criar playlist…"; onTriggered: createDialog.open() } MenuItem {text:"Criar com Text to Tonalify…";visible:panel.textPlaylistAvailable;onTriggered:panel.textPlaylistRequested()} }
        }
        Label { visible: panel.notice.length>0; text: panel.notice; textFormat: Text.PlainText; wrapMode: Text.WordWrap; color: "#ffcc8d"; Layout.fillWidth: true }
        TabBar {
            id: tabs; Layout.fillWidth: true
            visible:currentIndex!==2
            onCurrentIndexChanged: {if(panel.audioEngine)panel.audioEngine.visualizerActive=panel.visible && currentIndex===2 && songPages.currentIndex===1 && (panel.controller.background==="Ondas" || panel.controller.background==="Espectro");Qt.callLater(panel.ensureLyrics);if(currentIndex===0)panel.reloadLibrary(false)}
            TabButton { Accessible.name:"Biblioteca";contentItem:ActionIcon{accentInk:panel.tone.accent;symbol:"library";description:"Biblioteca";filled:tabs.currentIndex===0;onClicked:tabs.currentIndex=0} }
            TabButton { visible:false;width:0;implicitWidth:0;Accessible.name:"Estatísticas";contentItem:ActionIcon{accentInk:panel.tone.accent;symbol:"chart";description:"Estatísticas";filled:tabs.currentIndex===1;onClicked:tabs.currentIndex=1} }
            TabButton { Accessible.name:"Letras";contentItem:ActionIcon{accentInk:panel.tone.accent;symbol:"lyrics";description:"Letras";filled:tabs.currentIndex===2;onClicked:panel.openLyricsTab()} }
        }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; currentIndex: tabs.currentIndex
            ColumnLayout {
                RowLayout {visible:!!panel.mixController&&!panel.allLibrary
                    ActionIcon{accentInk:panel.tone.accent;symbol:"shake";description:"Shake: sortear ordem; segure para restaurar";filled:panel.listShaken;onClicked:{panel.mixController.cancel();panel.listShaken=true;panel.mixSeed=Math.floor(Math.random()*2147483647);panel.reloadLibrary(true);if(!panel.pagedLibrary)panel.refresh()}onPressAndHold:{panel.listShaken=false;panel.reloadLibrary(true);if(!panel.pagedLibrary)panel.refresh()}}
                    ActionIcon{accentInk:panel.tone.accent;symbol:"random";description:"Reprodução aleatória";filled:panel.randomPlayback;onClicked:{panel.mixController.cancel();panel.randomPlayback=!panel.randomPlayback}}
                    ActionIcon{accentInk:panel.tone.accent;symbol:"discover";description:"Descoberta 2+1";filled:panel.discoveryPlayback;onClicked:{panel.mixController.cancel();panel.discoveryPlayback=!panel.discoveryPlayback}}
                    Label{text:panel.mixController?panel.mixController.status:"";wrapMode:Text.WordWrap;Layout.fillWidth:true;color:"#9bcfe1"}
                }
                RowLayout {
                    ComboBox { Layout.fillWidth: true; textRole: "name"; valueRole: "id"; model: [{name:"Músicas favoritas",id:""}].concat(panel.pagedLibrary?[{name:"Todas as músicas locais",id:"@all"}]:[]).concat(panel.controller.playlists); currentIndex:Math.max(0,model.findIndex(item=>item.id===(panel.allLibrary?"@all":panel.selectedPlaylist)))
                        onActivated:panel.selectLibrary(currentValue) }
                    Button { text: "Criar"; onClicked: createDialog.open() }
                    Button { text: "Renomear"; enabled: !!panel.selectedPlaylist; onClicked: renameDialog.open() }
                    Button { text: "Excluir playlist"; enabled: !!panel.selectedPlaylist; onClicked: deleteDialog.open() }
                }
                RowLayout {visible:panel.allLibrary;Layout.fillWidth:true
                    TextField {id:librarySearch;Layout.fillWidth:true;placeholderText:"Buscar no título ou artista";maximumLength:200
                        onTextEdited:librarySearchDelay.restart()
                        onAccepted:{librarySearchDelay.stop();panel.reloadLibrary(true)}
                    }
                    Label {text:panel.libraryTotal+" músicas únicas"}
                    Timer {id:librarySearchDelay;interval:250;onTriggered:panel.reloadLibrary(true)}
                }
                RowLayout {visible:panel.textPlaylistAvailable
                    Button {text:"Criar com Text to Tonalify…";onClicked:panel.textPlaylistRequested()}
                    Button {text:"Enviar / concluir no Spotify…";enabled:panel.selectedPlaylist.length>0;onClicked:panel.textPlaylistResume(panel.selectedPlaylist)}
                }
                RowLayout {visible:panel.selectedPlaylist.length>0
                    Button {visible:panel.transportPlayer!==null;text:"Adicionar esta playlist à fila";onClicked:{
                        panel.transportPlayer.insertTracksInQueue(panel.controller.playlistTracks(panel.selectedPlaylist),2)
                    }}
                    // 0.20.0: cartão personalizável; link só se a playlist já tiver cópia no Spotify.
                    Button {objectName:"personalPlaylistShare";text:"Compartilhar cartão…";onClicked:{
                        const d=panel.controller.playlistDetails(panel.selectedPlaylist)||{};const n=panel.controller.playlistTracks(panel.selectedPlaylist).length
                        shareSong.presentCollection({title:d.name||"",subtitle:"Playlist pessoal · "+(n===1?"1 música":n+" músicas"),image:d.cover||"",
                            link:/^[A-Za-z0-9]{22}$/.test(d.spotifyId||"")?"https://open.spotify.com/playlist/"+d.spotifyId:"",kind:"playlist"})
                    }}
                }
                RowLayout {visible:panel.selectedPlaylist.length>0;Layout.fillWidth:true
                    property var info:{panel.revision;return panel.selectedPlaylist&&typeof panel.controller.playlistDetails==="function"?panel.controller.playlistDetails(panel.selectedPlaylist):({})}
                    Image {source:parent.info.cover || "";visible:source.toString().length>0;sourceSize.width:120;sourceSize.height:120;Layout.preferredWidth:90;Layout.preferredHeight:90;fillMode:Image.PreserveAspectFit}
                    ColumnLayout {Layout.fillWidth:true
                        Label {text:parent.parent.info.name || "";textFormat:Text.PlainText;font.pixelSize:20;font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
                        Label {text:parent.parent.info.description || "";textFormat:Text.PlainText;wrapMode:Text.WordWrap;color:"#b5c9d6";Layout.fillWidth:true}
                    }
                }
                Label { text: "Coleções pessoais neste aparelho. No Tonalify, as playlists da conta também estão em Sua Biblioteca."; wrapMode: Text.WordWrap; Layout.fillWidth: true; color: "#b5c9d6" }
                ListView {
                    id: saved; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6; model: panel.displayTracks; enabled:!panel.libraryLoading
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property var modelData; required property int index
                        width: saved.width; height: 72; color: "#21313e"; radius: 8
                        RowLayout { anchors.fill: parent; anchors.margins: 10
                            ColumnLayout { Layout.fillWidth: true
                                Label { text: modelData.title; textFormat: Text.PlainText; elide: Text.ElideRight; Layout.fillWidth: true; font.bold: true }
                                Label { text: (modelData.artist || "Artista não informado")+" • "+modelData.provider; textFormat: Text.PlainText; color: "#b5c9d6"; elide: Text.ElideRight; Layout.fillWidth: true }
                            }
                            Button { text: "▶"; onClicked: panel.playSelection(index) }
                            Button { text: panel.selectedPlaylist?"Remover":"♥"; onClicked: panel.selectedPlaylist?panel.controller.removeFromPlaylist(panel.selectedPlaylist,panel.pagedLibrary?modelData.sourcePosition:index):panel.controller.favorite(modelData) }
                        }
                    }
                    Label { anchors.centerIn: parent; visible: saved.count===0; text: panel.libraryLoading?"Carregando músicas…":panel.allLibrary?"Nenhuma música encontrada.":"Marque uma música com ♥ ou adicione faixas a uma playlist."; wrapMode: Text.WordWrap; width: parent.width-30; horizontalAlignment: Text.AlignHCenter }
                }
                RowLayout {visible:panel.pagedLibrary&&(panel.libraryPrevious.length>0||panel.libraryNext.length>0)
                    Button {text:"Página anterior";enabled:!panel.libraryLoading&&panel.libraryPrevious.length>0;onClicked:panel.rewindLibrary()}
                    Button {text:"Próxima página";enabled:!panel.libraryLoading&&panel.libraryNext.length>0;onClicked:panel.advanceLibrary()}
                }
            }
            ColumnLayout {
                Label { visible:!!panel.stats.historyError;Layout.fillWidth:true;wrapMode:Text.Wrap;color:"#ffce76";text:"Não foi possível consultar todo o histórico. Os dados podem estar incompletos." }
                Label { text:"Seu ritmo"; font.pixelSize:28; font.bold:true }
                Label { text:"Artistas, músicas e estilos que marcaram seus dias"; color:"#a5a8ad" }
                RowLayout {
                    ComboBox { id: period;objectName:"statisticsPeriod"; textRole: "text"; valueRole: "value"; model:[{text:"1 semana",value:7},{text:"1 mês",value:30},{text:"3 meses",value:90},{text:"6 meses",value:180},{text:"1 ano",value:365},{text:"Desde o começo",value:0}]; onActivated: panel.refresh() }
                    ComboBox { id: dimension; textRole: "text"; valueRole: "value"; model:[{text:"Bandas / artistas",value:"artists"},{text:"Músicas",value:"tracks"},{text:"Álbuns",value:"albums"},{text:"Estilos",value:"genres"},{text:"Por dia",value:"days"}]; onActivated: panel.refresh() }
                    CheckBox { text: "Registrar escutas locais"; checked: panel.controller.historyEnabled; onToggled: panel.controller.historyEnabled=checked }
                    Button { text: "Apagar histórico"; onClicked: clearDialog.open() }
                }
                Rectangle { Layout.fillWidth:true; implicitHeight:88; color:"#20313d"; radius:14; border.color:"#2c4454"
                    Column { anchors.fill:parent; anchors.margins:14; spacing:5
                        Label { text:panel.formatDurationPt(panel.stats.ms || 0)+" de música"; font.pixelSize:24; font.bold:true }
                        Label { text:(panel.stats.plays || 0)+" escutas qualificadas • "+((panel.stats.repertoire&&panel.stats.repertoire.headline)||panel.stats.vibe||"Seu histórico começa aqui"); color:"#b8c6ce"; width:parent.width; elide:Text.ElideRight }
                    }
                }
                Rectangle {Layout.fillWidth:true;implicitHeight:116;radius:14;color:"#24283d";border.color:"#353c59"
                    Column {anchors.fill:parent;anchors.margins:14;spacing:4
                        Label{text:"CLIMA DO REPERTÓRIO (PERÍODO COMPLETO) • abrir análise";font.pixelSize:11;color:"#b5c9d6"}
                        Label{text:(panel.stats.repertoire&&panel.stats.repertoire.headline)||panel.stats.vibe||"Dados insuficientes";font.pixelSize:19;font.bold:true;width:parent.width;elide:Text.ElideRight}
                        Label{text:(panel.stats.repertoire&&panel.stats.repertoire.summary)||panel.stats.explanation||"";width:parent.width;wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight;font.pixelSize:12;color:"#d4dde6"}
                        Label{text:"Clima sonoro (DSP local) e temas das letras são exibidos separadamente; sem diagnóstico pessoal.";width:parent.width;elide:Text.ElideRight;font.pixelSize:10;color:"#9cb2c2"}
                    }
                    MouseArea{anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:climate.open()}
                }
                ListView {
                    id: chart; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6; model: panel.stats.rows || []; ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property var modelData
                        readonly property real ratio: Math.max(0.02, Math.min(1.0, (modelData.ms||0) / Math.max(1, ...(panel.stats.rows||[]).map(r=>r.ms||0))))
                        width: chart.width; height: 60; color: "#18242e"; radius: 8; border.color: "#253847"
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: modelData.label; textFormat: Text.PlainText; font.bold: true; font.pixelSize: 13; elide: Text.ElideRight; Layout.fillWidth: true }
                                Label { text: (dimension.currentValue==="genres"&&modelData.share>0?(modelData.share.toFixed(1)+"% · "):"")+panel.formatDurationPt(modelData.ms)+" · "+modelData.plays+" escutas"; textFormat: Text.PlainText; font.pixelSize: 12; color: "#b5c9d6" }
                            }
                            Rectangle {
                                Layout.fillWidth: true; height: 8; radius: 4; color: "#0f1922"
                                Rectangle { width: Math.max(6, parent.width * ratio); height: parent.height; radius: 4; color: panel.tone.accent }
                            }
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { drill.report=modelData;drill.open() } }
                    }
                    Label { anchors.centerIn: parent; visible: chart.count===0; text: "Seu histórico começa aqui\nOuça músicas para descobrir seus artistas e estilos mais ouvidos."; wrapMode: Text.WordWrap; width: parent.width-30; horizontalAlignment: Text.AlignHCenter; color:"#a5a8ad" }
                }
                Label { text: "Sugestões editoriais por estilo informado • toque para buscar"; color: "#b5c9d6" }
                Flow { Layout.fillWidth: true; spacing: 6; Repeater { model: (panel.stats.recommendationCards&&panel.stats.recommendationCards.length)?panel.stats.recommendationCards:(panel.stats.recommendations||[]).map(a=>({artist:a,reason:""})); Button { required property var modelData; text: modelData.reason?(modelData.artist+" · "+modelData.reason):modelData.artist; onClicked: {panel.discover(modelData.artist);panel.close()} } } }
            }
            ColumnLayout {
                ListView {
                    id:songPages;objectName:"songPages";Layout.fillWidth:true;Layout.fillHeight:true;orientation:ListView.Vertical
                    clip:true;snapMode:ListView.SnapOneItem;boundsBehavior:Flickable.StopAtBounds;highlightRangeMode:ListView.StrictlyEnforceRange
                    preferredHighlightBegin:0;preferredHighlightEnd:0;highlightMoveDuration:260;maximumFlickVelocity:1500
                    onCurrentIndexChanged:{if(currentIndex===2&&typeof panel.controller.loadArtistNotes==="function")panel.controller.loadArtistNotes();if(panel.audioEngine)panel.audioEngine.visualizerActive=panel.visible&&currentIndex===1&&(panel.controller.background==="Ondas"||panel.controller.background==="Espectro")}
                    model:ObjectModel{
                        ColumnLayout {width:songPages.width;height:songPages.height;spacing:8
                Item { Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:60;clip:true
                    LivingSceneOverlay {
                        anchors.fill:parent
                        themeId:panel.tone.id||"tonal"
                        lyricMode:""
                        playing:panel.playing
                        active:panel.visible&&songPages.currentIndex===0
                        planeMask:3
                        backdropOpacity:0.78
                        scrimOpacity:0.34
                    }
                    Rectangle{anchors.centerIn:parent;width:Math.min(parent.width,parent.height);height:width;radius:16;color:panel.tone.card
                        Rectangle{anchors.centerIn:parent;width:parent.width*.56;height:width;radius:width/2;color:panel.tone.accentDeep;border.color:panel.tone.accent
                            Rectangle{anchors.centerIn:parent;width:parent.width*.18;height:width;radius:width/2;color:panel.tone.panel}}
                        Label{anchors.bottom:parent.bottom;anchors.bottomMargin:18;anchors.horizontalCenter:parent.horizontalCenter;text:"Capa indisponível";color:panel.tone.textSecondary}
                        visible:songArt.status!==Image.Ready
                    }
                    readonly property bool christmasCover:panel.tone.id==="natal"&&songArt.status===Image.Ready&&songArt.paintedWidth>=160
                    readonly property bool coverAnimated:panel.visible&&songPages.currentIndex===0&&(typeof livingScene==="undefined"||!livingScene||livingScene.decorationsAnimated!==false)
                    ChristmasGarland {
                        objectName:"garlandBack";plane:"back";ownClock:false;phase:garlandFront.phase;anchors.centerIn:parent;visible:parent.christmasCover
                        coverWidth:songArt.paintedWidth;coverHeight:songArt.paintedHeight;playing:panel.playing;animationAllowed:parent.coverAnimated
                    }
                    readonly property real coverScale:typeof livingScene!=="undefined"&&livingScene&&livingScene.settings&&livingScene.settings.coverScale?livingScene.settings.coverScale:1.0
                    Image {id:songArt;objectName:"songArt";anchors.centerIn:parent;width:parent.width*parent.coverScale;height:parent.height*parent.coverScale;source:panel.controller.current.image||"";fillMode:Image.PreserveAspectFit;asynchronous:true;sourceSize.width:800;sourceSize.height:800}
                    CoverEffects {
                        anchors.centerIn:parent;width:songArt.paintedWidth;height:songArt.paintedHeight
                        visible:(panel.tone.id==="halloween"||panel.tone.id==="virada")&&songArt.status===Image.Ready
                        themeId:panel.tone.id;animationAllowed:panel.visible&&songPages.currentIndex===0
                    }
                    ChristmasGarland {
                        id:garlandFront;objectName:"garlandFront";plane:"front";anchors.centerIn:parent;visible:parent.christmasCover
                        coverWidth:songArt.paintedWidth;coverHeight:songArt.paintedHeight;playing:panel.playing;animationAllowed:parent.coverAnimated
                    }
                    ChristmasSanta {
                        objectName:"christmasSanta";visible:parent.christmasCover
                        width:songArt.paintedWidth*(typeof livingScene!=="undefined"&&livingScene&&livingScene.settings&&livingScene.settings.santaScale?livingScene.settings.santaScale:0.28);height:width
                        x:(parent.width+songArt.paintedWidth)/2-width+songArt.paintedWidth*.008
                        y:(parent.height+songArt.paintedHeight)/2-height+songArt.paintedWidth*.006
                        musicPlaying:panel.playing;animationAllowed:parent.coverAnimated
                    }
                    LivingSceneOverlay {
                        objectName:"songFrontParticles"
                        anchors.fill:parent
                        themeId:panel.tone.id||"tonal"
                        lyricMode:""
                        playing:panel.playing
                        active:panel.visible&&songPages.currentIndex===0
                        planeMask:4
                        showBackdrop:false
                    }
                }
                Label {text:panel.controller.current.title||"Escolha uma música";textFormat:Text.PlainText;font.pixelSize:28;font.bold:true;Layout.fillWidth:true;wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight}
                RowLayout {
                    Layout.fillWidth:true;spacing:4
                    Label {
                        objectName:"songArtistLink";text:panel.controller.current.artist||"";textFormat:Text.PlainText
                        readonly property bool navigable:panel.controller.current.provider==="Spotify"&&/^[A-Za-z0-9]{22}$/.test(panel.controller.current.artistId||"")
                        color:artistLinkMouse.containsMouse&&navigable?panel.tone.accentText:panel.tone.textSecondary;font.underline:artistLinkMouse.containsMouse&&navigable
                        Layout.fillWidth:true;elide:Text.ElideRight
                        MouseArea{id:artistLinkMouse;anchors.fill:parent;enabled:parent.navigable;hoverEnabled:true;cursorShape:enabled?Qt.PointingHandCursor:Qt.ArrowCursor;onClicked:panel.artistRequested(panel.controller.current.artistId)}
                    }
                    Label {text:"·";color:panel.tone.textSecondary;visible:(panel.controller.current.artist||"").length>0&&(panel.controller.current.album||"").length>0}
                    Label {
                        objectName:"songAlbumLink";text:panel.controller.current.album||"";textFormat:Text.PlainText
                        readonly property bool navigable:panel.controller.current.provider==="Spotify"&&/^[A-Za-z0-9]{22}$/.test(panel.controller.current.albumId||"")
                        color:albumLinkMouse.containsMouse&&navigable?panel.tone.accentText:panel.tone.textSecondary;font.underline:albumLinkMouse.containsMouse&&navigable
                        Layout.fillWidth:true;elide:Text.ElideRight
                        MouseArea{id:albumLinkMouse;anchors.fill:parent;enabled:parent.navigable;hoverEnabled:true;cursorShape:enabled?Qt.PointingHandCursor:Qt.ArrowCursor;onClicked:panel.albumRequested(panel.controller.current.albumId)}
                    }
                }
                // Todos os controles juntos, perto da barra: Shake, Aleatório, anterior,
                // tocar, próxima, Repetir, Descoberta 2+1 e Fila. Os modos aplicam direto;
                // a janela Fila guarda a prévia com Aplicar.
                RowLayout {
                    objectName:"songControls"
                    Layout.alignment:Qt.AlignHCenter
                    spacing:4
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songShake";visible:panel.quickModes;enabled:!panel.mixController||!panel.mixController.busy;symbol:"shake";description:"Shake: sortear outra ordem da fila agora";onClicked:panel.applySongMode(0)}
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songRandom";visible:panel.quickModes;enabled:!panel.mixController||!panel.mixController.busy;symbol:"random";description:"Aleatório: tocar a fila em ordem aleatória / voltar à ordem";filled:!!panel.mixController&&panel.mixController.randomEnabled;onClicked:panel.applySongMode(1)}
                    ActionIcon { accentInk:panel.tone.accent;symbol:"prev";description:"Anterior"; enabled:!!panel.controller.current.title; onClicked:panel.previousRequested() }
                    ActionIcon { id:songPlay;objectName:"songPlayButton";implicitWidth:64;implicitHeight:64
                        background:Item{Rectangle{anchors.fill:parent;radius:32;color:panel.tone.accent;visible:panel.tone.id!=="halloween"&&panel.tone.id!=="natal"&&panel.tone.id!=="virada"} Image{anchors.fill:parent;visible:panel.tone.id==="virada";source:visible?"qrc:/themes/resources/theme-icons/virada_clock.png":"";mipmap:true} EmberRing{anchors.fill:parent;visible:panel.tone.id==="halloween";animationAllowed:panel.visible&&songPages.currentIndex===0} ChristmasRing{anchors.fill:parent;visible:panel.tone.id==="natal";animationAllowed:panel.visible&&songPages.currentIndex===0;ownClock:!garlandFront.visible;phase:garlandFront.visible?garlandFront.phase:0}}
                        scale:(panel.tone.id==="halloween"||panel.tone.id==="natal")&&down?.92:1;Behavior on scale{NumberAnimation{duration:100}}
                        contentItem:TransportGlyph{objectName:"transportGlyph";playing:panel.playing;ink:panel.tone.id==="halloween"?panel.tone.accent:panel.tone.id==="natal"?"#ffe39c":panel.tone.id==="virada"?"#ffdb91":"#f5f5f5";animationAllowed:songPlay.visible}
                        ink:panel.tone.id==="halloween"?panel.tone.accent:"#f5f5f5";accentInk:panel.tone.accent;symbol:panel.playing?"pause":"play";description:panel.playing?"Pausar":"Reproduzir"; enabled:!!panel.controller.current.title; onClicked:panel.togglePlayback() }
                    ActionIcon { accentInk:panel.tone.accent;symbol:"next";description:"Próxima"; enabled:!!panel.controller.current.title; onClicked:panel.nextRequested() }
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songRepeat";visible:!!panel.transportPlayer&&typeof panel.transportPlayer.cycleRepeat==="function";symbol:panel.transportPlayer&&panel.transportPlayer.repeatMode==="track"?"repeat1":"repeat";filled:!!panel.transportPlayer&&panel.transportPlayer.repeatMode!=="off";description:!panel.transportPlayer||panel.transportPlayer.repeatMode==="off"?"Repetir a fila":panel.transportPlayer.repeatMode==="context"?"Repetindo a fila: repetir só esta música":"Repetindo esta música: desligar repetição";onClicked:panel.transportPlayer.cycleRepeat()}
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songDiscovery";visible:panel.quickModes;enabled:!panel.mixController||!panel.mixController.busy;symbol:"discover";description:panel.mixController&&panel.mixController.busy?panel.mixController.status:"Descoberta 2+1: duas da fila, uma descoberta / desligar";filled:!!panel.mixController&&panel.mixController.discoveryEnabled;onClicked:panel.applySongMode(2)}
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songQueueButton";visible:panel.quickModes;symbol:"queue";description:"Fila: ver, preparar com prévia e aplicar";onClicked:panel.openQueue()}
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songTransitionsButton";visible:panel.quickModes&&!!panel.transportPlayer&&typeof panel.transportPlayer.transitionsEnabled!=="undefined";symbol:"transition";filled:!!panel.transportPlayer&&!!panel.transportPlayer.transitionsEnabled;description:"Transições entre músicas: efeitos de DJ e tempo de mesclagem";onClicked:songTransitions.open()}
                    ActionIcon{accentInk:panel.tone.accent;objectName:"songJamButton";visible:panel.quickModes;symbol:"jam";description:"Jam com amigos";onClicked:panel.jamRequested()}
                }
                RowLayout {
                    Label { text:panel.formatClock(songSeek.pressed?songSeek.value:panel.position); color:panel.tone.textSecondary; font.pixelSize:12; font.features:({"tnum":1}) }
                    Slider { id:songSeek; objectName:"songSeek"; Layout.fillWidth:true; Layout.preferredHeight:look.thumbShape==="star"?68:look.thumbShape==="comet"?36:-1; from:0; to:Math.max(1,panel.controller.current.durationMs || 0); enabled:(panel.controller.current.durationMs || 0)>0
                        property real dragTarget:-1
                        readonly property var look:panel.tone.seek
                        readonly property bool active:hovered||pressed
                        Binding on value { value:panel.position; when:!songSeek.pressed&&songSeek.dragTarget<0; restoreMode:Binding.RestoreNone }
                        onMoved:{if(pressed)dragTarget=value;else panel.controller.seek(Math.round(value))}
                        onPressedChanged:if(!pressed&&dragTarget>=0){panel.controller.seek(Math.round(dragTarget));dragTarget=-1}
                        background:Rectangle{x:songSeek.leftPadding;y:songSeek.topPadding+songSeek.availableHeight/2-height/2;width:songSeek.availableWidth;height:songSeek.active?songSeek.look.activeHeight:songSeek.look.height;radius:height/2;color:songSeek.look.track
                            Rectangle{width:Math.max(parent.height,songSeek.visualPosition*parent.width);height:parent.height;radius:height/2;visible:songSeek.look.thumbShape!=="drop"&&songSeek.look.thumbShape!=="star";gradient:Gradient{orientation:Gradient.Horizontal;GradientStop{position:0;color:(songSeek.active?songSeek.look.activeFill:songSeek.look.fill)[0]}GradientStop{position:1;color:(songSeek.active?songSeek.look.activeFill:songSeek.look.fill)[1]}}}
                            BloodSurface { x:-thumbSize/2;trackInset:thumbSize/2;width:parent.width+thumbSize;height:44;y:parent.height/2-height/2;visible:songSeek.look.thumbShape==="drop";progress:songSeek.visualPosition;barHeight:parent.height;thumbSize:songSeek.look.thumbSize;showThumb:songSeek.enabled;playing:panel.playing;animationAllowed:panel.visible&&songPages.currentIndex===0;fillColor:songSeek.look.fill[0];endColor:songSeek.look.fill[1] }
                            ChristmasSurface { ownClock:!garlandFront.visible;phase:garlandFront.visible?garlandFront.phase:0;x:-thumbSize/2;trackInset:thumbSize/2;width:parent.width+thumbSize;height:68;y:parent.height/2-height/2;visible:songSeek.look.thumbShape==="star";progress:songSeek.visualPosition;barHeight:parent.height;thumbSize:songSeek.look.thumbSize;showThumb:songSeek.enabled;playing:panel.playing;animationAllowed:panel.visible&&songPages.currentIndex===0 }
                        }
                        handle:Item{x:songSeek.leftPadding+songSeek.visualPosition*songSeek.availableWidth-width/2;y:songSeek.topPadding+songSeek.availableHeight/2-height/2;readonly property int size:songSeek.look.thumbSize+(songSeek.pressed?2:0);width:songSeek.look.thumbShape==="pill"?Math.round(size*1.6):size;height:songSeek.look.thumbShape==="pill"?Math.round(size*0.8):size;visible:songSeek.look.thumbShape!=="drop"&&songSeek.look.thumbShape!=="star"&&songSeek.enabled&&(songSeek.look.thumbAlways||songSeek.active)
                            Rectangle{visible:songSeek.look.glow;anchors.centerIn:parent;width:parent.width+10;height:parent.height+10;radius:height/2;color:songSeek.look.thumbBorder;opacity:songSeek.pressed?0.45:0.28}
                            Image{anchors.fill:parent; visible:songSeek.look.thumbShape==="comet"; source:visible?"qrc:/themes/resources/theme-icons/virada_comet.png":"";mipmap:true}
                            Rectangle{visible:songSeek.look.thumbShape!=="drop"&&songSeek.look.thumbShape!=="comet";anchors.centerIn:parent;width:songSeek.look.thumbShape==="diamond"?Math.round(parent.width*0.75):parent.width;height:songSeek.look.thumbShape==="diamond"?Math.round(parent.height*0.75):parent.height;rotation:songSeek.look.thumbShape==="diamond"?45:0;radius:songSeek.look.thumbShape==="diamond"?2:height/2;color:songSeek.look.thumb;border.width:songSeek.look.thumbShape==="ring"?3:(songSeek.look.thumbBorder!==songSeek.look.thumb?2:0);border.color:songSeek.look.thumbBorder}

                        }
                    }
                    Label { text:panel.formatClock(panel.controller.current.durationMs||0); color:panel.tone.textSecondary; font.pixelSize:12; font.features:({"tnum":1}) }
                }

                        }
                        ColumnLayout {width:songPages.width;height:songPages.height;spacing:8
                RowLayout {
                    // Cabeçalho da letra: só ícones; alternadores azuis quando ligados.
                    ActionIcon { accentInk:panel.tone.accent;symbol:"refresh";description:"Atualizar letra"; enabled: !panel.controller.busy; onClicked:{panel.translatedTrack="";if(typeof panel.controller.reloadLyrics==="function")panel.controller.reloadLyrics();else panel.controller.fetchLyrics()} }
                    ActionIcon { accentInk:panel.tone.accent;symbol:"font";description:"Fontes e cores";onClicked:appearance.open() }
                    ActionIcon { accentInk:panel.tone.accent;symbol:"expand";description:"Expandir letras em tela cheia";onClicked:fullscreen.present() }
                    ActionIcon { objectName:"songSyncToggle";accentInk:"#35a7ff";filled:panel.controller.syncEnabled;symbol:"sync";description:panel.controller.syncEnabled?"Sincronia ligada: desligar":"Sincronia da letra: ligar";onClicked:panel.controller.syncEnabled=!panel.controller.syncEnabled }
                    ActionIcon { objectName:"songExportSync";symbol:"save";description:"Baixar o ajuste de sincronia";onClicked:syncExport.open() }
                    ActionIcon {symbol:"plus";description:"Importar / editar letra";onClicked:editDialog.open()}
                }
                LyricModeSelector { id:songLyricModes;Layout.fillWidth:true;controller:panel.controller;onModeChosen:panel.ensureLyrics() }
                Label { text: panel.controller.lyricStatus; textFormat: Text.PlainText; wrapMode: Text.WordWrap; Layout.fillWidth: true; color: "#b5c9d6" }
                Label { visible:songLyricModes.sourcesExpanded;text:"Buscar envia título/artista ao LRCLIB e às fontes alternativas ativadas; traduzir envia os versos, sem os tempos, ao MyMemory e, quando a cota gratuita do dia acaba, ao Google Tradutor.";wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:11;color:"#a3b8c8" }
                RowLayout {
                    ComboBox { model:stage.modes; Component.onCompleted: currentIndex=Math.max(0,model.indexOf(panel.controller.background)); onActivated: {panel.controller.background=currentText;panel.audioEngine.visualizerActive=panel.visible && tabs.currentIndex===2 && songPages.currentIndex===1 && (currentText==="Ondas"||currentText==="Espectro");stage.requestPaint()} }
                    Button { text: "Escolher foto da banda"; onClicked: photoPicker.open() }
                    Label { visible:songPages.width>800;text: "Ondas / espectro: PCM real antes do volume"; font.pixelSize: 11; color: "#a3b8c8" }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; color: "#070f18"; radius: 10; clip: true
                    LivingSceneOverlay {
                        anchors.fill: parent
                        themeId: panel.tone.id || "tonal"
                        lyricMode: panel.controller.background
                        playing: panel.playing
                        active: panel.visible && tabs.currentIndex===2 && songPages.currentIndex===1 && !fullscreen.visible
                    }
                    Image { anchors.fill: parent; source: panel.controller.background==="Foto"?panel.controller.photo:panel.controller.background==="Capa"?(panel.controller.current.image || ""):""; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize.width: 1400; sourceSize.height: 1000 }
                    LyricBackdrop {id:stage;anchors.fill:parent;mode:panel.controller.background;playing:panel.playing;active:panel.visible&&tabs.currentIndex===2&&songPages.currentIndex===1&&!fullscreen.visible;metrics:panel.audioEngine ? panel.audioEngine.metrics : ({})}
                    Rectangle { anchors.fill: parent; color: "#55040a12" }
                    ListView {
                        id: lyrics; anchors.fill: parent; anchors.margins: 18; model: panel.controller.lines; clip: true; spacing: 20; ScrollBar.vertical: ScrollBar {}
                        header: Item { height: 24 }
                        footer: Item { height: 100 }
                        delegate: Item {
                            required property var modelData; required property int index
                            readonly property bool shown: LyricView.rowVisible(modelData, panel.lyricMode, panel.controller.translationInfo)
                            width: lyrics.width-18;visible:shown;height:shown?versePair.implicitHeight:0
                            Column {id:versePair;width:parent.width;spacing:6
                                StyledVerse{objectName:"panelLyricMain";width:parent.width;text:LyricView.mainText(modelData,panel.lyricMode,panel.controller.translationInfo,modelData.time>=0);opacity:LyricView.originalFallback(modelData,panel.lyricMode,panel.controller.translationInfo)?0.6:1;appearance:panel.controller.lyricStyle;playing:panel.playing&&panel.visible}
                                StyledVerse{objectName:"panelLyricTranslation";width:parent.width;text:LyricView.secondText(modelData,panel.lyricMode,panel.controller.translationInfo);visible:text.length>0;translation:true;appearance:panel.controller.lyricStyle;playing:panel.playing&&panel.visible}
                            }
                            MouseArea{anchors.fill:parent;onClicked:panel.controller.alignLyrics(index,panel.position)}

                        }
                    }
                }
                        }
                        ScrollView {width:songPages.width;height:songPages.height;clip:true;contentWidth:availableWidth
                            ColumnLayout {width:songPages.width-24;spacing:20
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 10
                                    Label {text:panel.controller.current.artist||"Sobre o artista";textFormat:Text.PlainText;font.pixelSize:30;font.bold:true;wrapMode:Text.Wrap;Layout.fillWidth:true}
                                    Rectangle {
                                        visible: !!((panel.controller.artistNotes||{}).status)
                                        radius: 12; color: (panel.controller.artistNotes||{}).bandEnded ? "#4b242c" : "#1d3d4a"
                                        implicitWidth: statusLbl.implicitWidth + 18; implicitHeight: statusLbl.implicitHeight + 8
                                        Label { id: statusLbl; anchors.centerIn: parent; text: (panel.controller.artistNotes||{}).status || ""; font.pixelSize: 12; font.bold: true; color: "#fff4e2" }
                                    }
                                }
                                Label {text:"Bastidores do artista";font.pixelSize:20;color:panel.tone.textSecondary}
                                Label {text:(panel.controller.artistNotes||{}).message||"Curiosidades e trajetória · MusicBrainz";Layout.fillWidth:true;wrapMode:Text.Wrap;color:panel.tone.textSecondary}
                                Button{visible:!!(panel.controller.artistNotes||{}).retry;text:"Tentar novamente";onClicked:panel.controller.retryArtistNotes()}
                                Repeater{model:(panel.controller.artistNotes||{}).facts||[];Label{required property string modelData;text:modelData;textFormat:Text.PlainText;Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:16}}
                                Repeater {
                                    model: [
                                        { key: "active", title: (panel.controller.artistNotes||{}).group ? "Formação atual" : "Grupos atuais" },
                                        { key: "last_known", title: "Última formação conhecida" },
                                        { key: "former", title: (panel.controller.artistNotes||{}).group ? "Ex-integrantes" : "Grupos anteriores" },
                                        { key: "unknown_period", title: "Período não informado" }
                                    ]
                                    delegate: ColumnLayout {
                                        required property var modelData
                                        readonly property var rows: panel.membersByStatus(modelData.key)
                                        visible: rows.length > 0
                                        Layout.fillWidth: true; spacing: 6
                                        Label { text: modelData.title; font.pixelSize: 16; font.bold: true; color: panel.tone.accentText }
                                        Repeater {
                                            model: rows
                                            Label { required property var modelData; text: modelData.line || modelData.name; textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 14 }
                                        }
                                    }
                                }
                                Label{readonly property int more:((panel.controller.artistNotes||{}).memberTotal||0)-((panel.controller.artistNotes||{}).members||[]).length;visible:more>0;text:"+ "+more+" outros registros";color:panel.tone.textSecondary}
                                Button{visible:!!(panel.controller.artistNotes||{}).url;text:"Fonte: MusicBrainz · dados colaborativos; idades pelas datas registradas";onClicked:Qt.openUrlExternally(panel.controller.artistNotes.url)}
                                // Público no Spotify: ouvintes mensais, posição (só top 500) e cidades com mais ouvintes.
                                ColumnLayout{id:audience;Layout.fillWidth:true;spacing:6;visible:!!audience.stats&&(audience.stats.monthlyListeners>=0||(audience.stats.cities||[]).length>0)
                                    property var stats:null
                                    readonly property string artistId:panel.controller.current.artistId||""
                                    readonly property var catalog:typeof App!=="undefined"&&App.catalogStats?App.catalogStats:null
                                    function refresh(){stats=null;if(catalog&&/^[A-Za-z0-9]{22}$/.test(artistId))catalog.artistStats(artistId)}
                                    onArtistIdChanged:refresh()
                                    Component.onCompleted:refresh()
                                    Connections{target:audience.catalog;ignoreUnknownSignals:true;function onArtistStatsReady(id,stats){if(id===audience.artistId)audience.stats=stats}}
                                    Label{text:"Público no Spotify";font.pixelSize:18;font.bold:true}
                                    Label{Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:15;text:{const s=audience.stats||{};const parts=[];if(s.monthlyListeners>=0)parts.push(Number(s.monthlyListeners).toLocaleString(Qt.locale("pt_BR"),"f",0)+" ouvintes mensais");if(s.followers>=0)parts.push(Number(s.followers).toLocaleString(Qt.locale("pt_BR"),"f",0)+" seguidores");if(s.worldRank>0)parts.push("#"+s.worldRank+" no mundo em ouvintes mensais");return parts.join(" · ")}}
                                    Label{visible:((audience.stats||{}).cities||[]).length>0;text:"Principais cidades ouvintes";color:panel.tone.textSecondary}
                                    Repeater{
                                        model:((audience.stats||{}).cities||[]).slice(0,5)
                                        ColumnLayout {
                                            required property var modelData
                                            readonly property real maxCity: Math.max(1, ...(((audience.stats||{}).cities||[]).slice(0,5).map(c=>Number(c.listeners)||0)))
                                            Layout.fillWidth: true; spacing: 2
                                            Label{text:modelData.city+", "+modelData.country+" · "+Number(modelData.listeners).toLocaleString(Qt.locale("pt_BR"),"f",0)+" ouvintes";font.pixelSize:14}
                                            Rectangle { Layout.fillWidth: true; height: 6; radius: 3; color: "#15212c"; Rectangle { width: Math.max(8, parent.width * (Number(modelData.listeners)||0) / maxCity); height: parent.height; radius: 3; color: panel.tone.accent } }
                                        }
                                    }
                                    Label{text:"Fonte: Spotify · página pública do artista";color:panel.tone.textSecondary;font.pixelSize:11}
                                }
                                Label{text:"Continue a descoberta";font.pixelSize:22;font.bold:true}
                                Label{text:"Sugestões editoriais por estilo; não são uma lista oficial de artistas relacionados.";Layout.fillWidth:true;wrapMode:Text.Wrap;color:panel.tone.textSecondary}
                                Flow{Layout.fillWidth:true;spacing:8;Repeater{model:(panel.controller.artistNotes||{}).related||[];Button{required property string modelData;text:modelData;onClicked:{panel.discover(modelData);panel.close()}}}}
                                Button{text:"Mais deste artista";onClicked:{panel.discover(panel.controller.current.artist||"");panel.close()}}
                            }
                        }
                    }
                }

            }
        }
    }
    }
    Loader{id:songTransitionsLoader;active:false;sourceComponent:Component{TransitionsDialog{player:panel.transportPlayer;accent:panel.tone.accent;surface:panel.tone.panel;ink:panel.tone.text;muted:panel.tone.textSecondary}}}
    QtObject{id:songTransitions;function open(){songTransitionsLoader.active=true;songTransitionsLoader.item.open()}}
    Dialog{id:queueDialog;objectName:"songQueueDialog";title:panel.queueEdited?"Prévia da nova fila":"Fila de reprodução";modal:true;parent:Overlay.overlay;anchors.centerIn:parent;width:Math.min(640,parent.width-32);height:Math.min(620,parent.height-48);standardButtons:Dialog.Close
        onClosed:{panel.pendingRemix=false;panel.queueLoading=false;panel.queueEdited=false;panel.songQueueSource=[]}
        palette.window:panel.tone.panel;palette.windowText:panel.tone.text;palette.text:panel.tone.text;palette.button:panel.tone.accentDeep;palette.buttonText:panel.tone.text
        background:Rectangle{color:panel.tone.panel;radius:18;border.color:panel.tone.divider}
        header:Label{text:queueDialog.title;color:"#f5f5f5";font.pixelSize:22;font.bold:true;padding:18}
        ColumnLayout{anchors.fill:parent
            RowLayout{visible:panel.quickModes
                Label{text:"Prévia:";color:panel.tone.textSecondary}
                ActionIcon{accentInk:panel.tone.accent;objectName:"previewShake";symbol:"shake";description:"Prévia com outra ordem";onClicked:panel.changeSongMode(0)}
                ActionIcon{accentInk:panel.tone.accent;objectName:"previewRandom";symbol:"random";description:"Prévia com reprodução aleatória / ordem da lista";filled:panel.randomPlayback;onClicked:panel.changeSongMode(1)}
                ActionIcon{accentInk:panel.tone.accent;objectName:"previewDiscovery";symbol:"discover";description:"Prévia com Descoberta 2+1 / desativar";filled:panel.discoveryPlayback;onClicked:panel.changeSongMode(2)}
            }
            Label{Layout.fillWidth:true;wrapMode:Text.Wrap;color:"#c4c7cc";text:panel.queueEdited?"Confira a ordem antes de aplicar às próximas músicas.":"Agora e próximas músicas informadas pelo Spotify. A fila do serviço pode ser parcial."}
            Label{visible:!!panel.mixController;color:panel.tone.accentText;text:panel.queueLoading?"Carregando a fila atual do Spotify…":panel.queueNotice|| (panel.mixController?panel.mixController.status:"");Layout.fillWidth:true;wrapMode:Text.Wrap}
            CheckBox{text:"Analisar letras das candidatas em segundo plano";visible:panel.mixController&&typeof panel.mixController.enrichmentEnabled!=="undefined";checked:panel.mixController?panel.mixController.enrichmentEnabled:false;onToggled:if(panel.mixController)panel.mixController.enrichmentEnabled=checked}
            Label{text:"Envia título, artista, álbum e duração ao LRCLIB; guarda apenas os temas. A fila confirmada permanece igual.";Layout.fillWidth:true;wrapMode:Text.Wrap;color:"#a5a8ad";font.pixelSize:11}
            Label{text:panel.mixController&&typeof panel.mixController.enrichmentStatus!=="undefined"?panel.mixController.enrichmentStatus:"";Layout.fillWidth:true;wrapMode:Text.Wrap;color:"#9bcfe1"}
            QueueEditor {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !panel.queueEdited && !!panel.transportPlayer && typeof panel.transportPlayer.editQueue === "function"
                player: panel.transportPlayer
                tone: panel.tone
                catalog: typeof App !== "undefined" && App.catalogStats ? App.catalogStats : null
                api: typeof App !== "undefined" && App.api ? App.api : null
                search: typeof App !== "undefined" && App.queueSearch ? App.queueSearch : null
            }
            ListView{visible:panel.queueEdited||!panel.transportPlayer||typeof panel.transportPlayer.editQueue!=="function";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:panel.queuedRows;spacing:8;ScrollBar.vertical:ScrollBar{}
                delegate:Column{required property var modelData;required property int index;width:ListView.view.width;spacing:3
                    Label{width:parent.width;text:(index===0?"Agora • ":index+" • ")+(modelData.title||"");textFormat:Text.PlainText;color:modelData.mixExternal?panel.tone.accentText:panel.tone.text;elide:Text.ElideRight;font.bold:true}
                    Label{width:parent.width;text:(modelData.artist||"")+(modelData.mixExternal?" • Descoberta":"");textFormat:Text.PlainText;color:"#a5a8ad";elide:Text.ElideRight}
                }
            }
            Button{text:"Aplicar ordem";visible:panel.queueEdited;enabled:!panel.queueLoading&&!panel.pendingRemix&&!panel.queueNotice&&panel.mixController&&!panel.mixController.busy&&panel.queuedRows.length>0;onClicked:{if(panel.queueAnchor!==(panel.controller.current.uri||"")){panel.notice="A música mudou. Prepare a fila novamente.";queueDialog.close();return}panel.mixController.applyPreview(panel.transportPlayer&&typeof panel.transportPlayer.positionMs==="number"?panel.transportPlayer.positionMs:panel.position);queueDialog.close()}}
        }
    }
    FileDialog{id:syncExport;fileMode:FileDialog.SaveFile;nameFilters:["Ajuste Tonal (*.json)"];onAccepted:panel.controller.exportSyncFeedback(selectedFile)}
    StatisticsDetail{id:drill;controller:panel.controller}
    footer:Label {padding:8;font.pixelSize:11;color:panel.tone.textSecondary;wrapMode:Text.WordWrap;text:{panel.revision;const info=panel.controller.storageInfo || ({});const kb=n=>n>=1048576?(n/1048576).toFixed(2)+" MiB":(n/1024).toFixed(1)+" KiB";return "Biblioteca no aparelho: "+kb(info.databaseBytes || 0)+(info.lastBackupBytes?" • Último backup exportado: "+kb(info.lastBackupBytes):" • Nenhum backup exportado neste aparelho")}}
    ClimateDetail{id:climate;controller:panel.controller;days:period.currentIndex<0?7:period.currentValue}
    LyricStyleDialog{id:appearance;controller:panel.controller}
    LyricsFullscreen{id:fullscreen;onRefreshRequested:panel.translatedTrack="";controller:panel.controller;playing:panel.playing;position:panel.position;metrics:panel.audioEngine ? panel.audioEngine.metrics : ({})}
    SongShareDialog{id:shareSong;objectName:"songShareDialog"}
    Dialog { id: createDialog; anchors.centerIn: parent; title:"Criar playlist pessoal"; standardButtons: Dialog.Ok|Dialog.Cancel; TextField { id: newName; placeholderText:"Nome da playlist"; maximumLength:100 } onAccepted: {let id=panel.controller.createPlaylist(newName.text);if(id&&panel.controller.current.title)panel.controller.addToPlaylist(id,panel.controller.current);newName.clear()} }
    Dialog { id: renameDialog; anchors.centerIn: parent; title:"Renomear playlist"; standardButtons: Dialog.Ok|Dialog.Cancel; TextField { id: renameField; placeholderText:"Novo nome"; maximumLength:100 } onAccepted: panel.controller.renamePlaylist(panel.selectedPlaylist,renameField.text) }
    Dialog { id: deleteDialog; anchors.centerIn: parent; title:"Excluir esta playlist pessoal?"; standardButtons: Dialog.Yes|Dialog.No; onAccepted: {panel.controller.deletePlaylist(panel.selectedPlaylist);panel.selectLibrary("")} }
    Dialog { id: clearDialog; anchors.centerIn: parent; title:"Apagar o histórico deste player?"; standardButtons: Dialog.Yes|Dialog.No; onAccepted: panel.controller.clearHistory() }
    Dialog {
        id: editDialog; anchors.centerIn: parent; title:"Dados e letra desta gravação"; width: Math.min(650,panel.width-40); height: Math.min(600,panel.height-40); standardButtons: Dialog.Close
        onOpened: {titleField.text=panel.controller.current.title || "";artistField.text=panel.controller.current.artist || "";genreField.text=panel.controller.current.genre || ""}
        ColumnLayout { anchors.fill: parent
            TextField { id:titleField; placeholderText:"Título"; Layout.fillWidth:true }
            TextField { id:artistField; placeholderText:"Banda / artista"; Layout.fillWidth:true }
            TextField { id:genreField; placeholderText:"Estilo (por exemplo grunge, punk, metal)"; Layout.fillWidth:true }
            Button { text:"Salvar dados"; onClicked: {panel.controller.editMetadata(titleField.text,artistField.text);panel.controller.setGenre(genreField.text)} }
            ScrollView { Layout.fillWidth:true;Layout.fillHeight:true; TextArea { id:lyricInput; placeholderText:"Cole letra TXT ou LRC; para tradução, use uma linha para cada linha da letra."; wrapMode:TextEdit.Wrap; textFormat:TextEdit.PlainText } }
            RowLayout { Button { text:"Usar como letra"; onClicked: {panel.controller.importLyrics(lyricInput.text,false);editDialog.close()} } Button { text:"Usar como tradução"; onClicked: {panel.controller.importLyrics(lyricInput.text,true);editDialog.close()} } }
        }
    }
    FileDialog { id:photoPicker; title:"Foto da banda"; nameFilters:["Imagens (*.jpg *.jpeg *.png *.webp)"]; onAccepted: panel.controller.photo=selectedFile.toString() }
}
