import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "qrc:/companion/qml/companion" as Personal
import QtQuick.Dialogs

ApplicationWindow {
    AboutUpdate { id: updates }
    Personal.GraphicsNotice {}
    // Backup só pelo menu Configurações: janelas próprias, sem abrir o painel Sua música.
    Personal.BackupActions { id: indieBackup; controller: music }
    id: window
    width: 1180; height: 820; minimumWidth: 800; minimumHeight: 600
    visible: false; title: hubMode ? "Tonal Hub" : "IndieTonal"
    flags: Qt.Window | Qt.FramelessWindowHint
    // Moldura própria (src/WindowFrame.h) e janela que reabre como foi fechada.
    menuBar: Personal.WindowTitleBar { window: window; color: window.color; ink: "#f4f6f8" }
    Personal.WindowMemory { window: window }
    readonly property bool halloween: indieTheme.themeId === "halloween"
    color: halloween ? indieTheme.current.bg : "#101316"
    palette.window: halloween ? indieTheme.current.panel : "#171c22"; palette.base: halloween ? indieTheme.current.card : "#202731"; palette.text: "#f4f6f8"
    palette.windowText: "#f4f6f8"; palette.button: halloween ? indieTheme.current.card : "#263240"; palette.buttonText: "#f4f6f8"
    palette.highlight: halloween ? indieTheme.current.accent : "#11afd1"; palette.highlightedText: "#081318"
    palette.placeholderText: "#9aaebb"
    palette.light: Qt.rgba(1, 1, 1, 0.12); palette.midlight: Qt.rgba(1, 1, 1, 0.2)
    property string selectedProvider: "all"
    property string selectedKind: "all"
    property string notice: ""
    property var playerItem: ({})
    property var playQueue: []
    property int queueIndex: -1
    property bool restoredPending: false
    property int restoredPositionMs: 0
    property string contextTitle: ""
    property string contextType: ""
    property bool songRequested: false
    property int musicRevision: 0
    function formatTime(ms) {
        const total = Math.max(0, Math.floor((ms || 0) / 1000))
        return Math.floor(total / 60) + ":" + (total % 60 < 10 ? "0" : "") + (total % 60)
    }
    function savePlaybackMemory() {
        if (hubMode || typeof playbackMemory === "undefined" || !playbackMemory) return
        if (!playerItem || !playerItem.title || queueIndex < 0 || queueIndex >= playQueue.length) return
        const pos = restoredPending ? restoredPositionMs : (audio ? audio.positionMs : 0)
        const dur = audio && audio.localActive && audio.durationMs > 0 ? audio.durationMs : (playerItem.durationMs || 0)
        const cur = Object.assign({}, playerItem, { durationMs: dur })
        playbackMemory.saveIndieState(cur, playQueue, queueIndex, pos, contextTitle, contextType)
    }
    function restorePlaybackMemory() {
        if (hubMode || typeof playbackMemory === "undefined" || !playbackMemory) return
        const mem = playbackMemory.loadIndieState()
        if (!mem || !mem.valid || !mem.queue || !mem.queue.length) return
        playQueue = mem.queue
        queueIndex = mem.queueIndex
        playerItem = mem.current
        restoredPositionMs = mem.positionMs || 0
        contextTitle = mem.contextTitle || ""
        contextType = mem.contextType || ""
        restoredPending = true
        music.selectTrack(playerItem)
    }
    function togglePlayback() {
        if (restoredPending) {
            // A posição só deixa de valer quando o áudio realmente abre (onLocalChanged): se a fonte
            // falhar ou o app fechar antes, a retomada continua disponível no mesmo ponto.
            const pos = restoredPositionMs
            if (playerItem.localFile) {
                audio.openFileAt(playerItem.localFile, pos)
            } else {
                playbackMemory.armResumePosition(pos)
                catalog.resolve(playerItem)
            }
            return
        }
        if (audio.sourceFailed) {
            if (queueIndex >= 0) {
                playbackMemory.armResumePosition(audio.positionMs)
                catalog.resolve(playerItem)
            }
            else filePicker.open()
            return
        }
        audio.toggleLocalPlay()
        savePlaybackMemory()
    }
    function openMusic(song=false,section=0){songRequested=song;if(musicLoader.item){if(song)musicLoader.item.showSong();else{musicLoader.item.section=section;musicLoader.item.open()}}else musicLoader.setSource("qrc:/companion/qml/companion/MusicPanel.qml",{controller:music,audioEngine:audio,section:song?2:section})}
    Loader { id: musicLoader; onLoaded: {if(window.songRequested)item.showSong();else item.open()} }
    Binding { target: musicLoader.item; property:"themeTokens"; value:indieTheme.current; when:!!musicLoader.item }
    Binding { target: musicLoader.item; property:"position"; value:restoredPending ? restoredPositionMs : (audio ? audio.positionMs : 0); when:!!musicLoader.item }
    Binding { target: musicLoader.item; property:"localEffectVolume"; value:Math.round(indieVolume.value); when:!!musicLoader.item }
    Binding { target: musicLoader.item; property:"playing"; value:audio ? audio.localPlaying : false; when:!!musicLoader.item }
    Connections { target: musicLoader.item; function onDiscover(artist){search.text=artist;catalog.search(artist,selectedProvider)} function onTogglePlayback(){window.togglePlayback()} function onPreviousRequested(){playAt(queueIndex-1)} function onNextRequested(){playAt(queueIndex+1)} }
    Connections { target: music; function onChanged(){window.musicRevision++} function onQueueRequested(tracks,index){contextTitle="";contextType="playlist";playQueue=tracks;playAt(index)} function onMessage(text){window.notice=text} function onSeekRequested(ms){if(window.restoredPending){window.restoredPositionMs=Math.max(0,ms);window.savePlaybackMemory()}} }
    function kindMatches(item, kind) {
        return kind === "all" || item.kind === kind || (kind === "album" && (item.kind === "playlist" || item.kind === "release"))
    }
    function playAt(index) {
        if (index < 0 || index >= playQueue.length) return
        restoredPending = false; restoredPositionMs = 0
        if (typeof playbackMemory !== "undefined" && playbackMemory) playbackMemory.armResumePosition(0)
        queueIndex = index; playerItem = playQueue[index]; music.selectTrack(playerItem)
        savePlaybackMemory()
        if(playerItem.localFile)audio.openFile(playerItem.localFile);else catalog.resolve(playerItem)
    }
    function playItem(item) {
        contextTitle = catalog.inDetail ? catalog.heading : (item.album || "")
        contextType = catalog.inDetail ? "album" : "queue"
        playQueue = catalog.items.filter(entry => entry.playable === true)
        playAt(playQueue.findIndex(entry => entry.provider === item.provider && entry.id === item.id))
    }
    function stopPlayback() { restoredPending = false; restoredPositionMs = 0; contextTitle = ""; contextType = ""; playQueue = []; queueIndex = -1; playerItem = ({}); if (typeof playbackMemory !== "undefined" && playbackMemory) playbackMemory.clearState(); audio.returnToSpotify() }
    function showPanel(name) { if(name==="graphics"){indieGraphics.open();return}if(name==="lyric-sources"){indieLyricSources.open();return}if(name==="dev-log"){indieDevLog.open();return}if(name==="music")openMusic();else if(name==="song")openMusic(true);else if(name==="statistics")openMusic(false,1);else if (name === "connections") { config.populate(); config.open() } else if (name === "effects") effects.open(); else if (name === "shows") selectedKind = "show" }
    Connections { target: hub; function onError(message) { window.notice = message } }
    Connections {
        target: catalog
        function onSearchStarted(query, provider) {
            selectedKind = "all"
            search.text = query
            selectedProvider = provider
            sources.currentIndex = Math.max(0, sources.model.indexOf(provider))
        }
    }
    Connections {
        target: audio
        function onLocalChanged() {
            if (audio.localActive && restoredPending) restoredPending = false
            if (!audio.sourceFailed && !audio.localPlaying && audio.durationMs > 0 && audio.positionMs >= audio.durationMs && queueIndex + 1 < playQueue.length) playAt(queueIndex + 1)
            else if (audio.localActive) savePlaybackMemory()
        }
    }
    Timer {
        interval: 5000; repeat: true
        running: !hubMode && !!audio && audio.localPlaying
        onTriggered: window.savePlaybackMemory()
    }
    onClosing: if (!hubMode) savePlaybackMemory()
    Component.onCompleted: {
        if (!hubMode) {
            restorePlaybackMemory()
            if (initialQuery.length > 1) catalog.search(initialQuery)
        }
    }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Label { text: hubMode ? "Tonal Hub" : "IndieTonal"; font.pixelSize: 28; font.bold: true; Layout.fillWidth: true }
            Button { text: "Tonalify"; onClicked: hub.spotify() }
            Button { text: hubMode ? "Abrir IndieTonal" : "Tonal Hub"; onClicked: hubMode ? hub.indie() : hub.hub() }
            ComboBox { objectName:"indieThemeSelector";visible: !hubMode; model: indieTheme.themes; textRole: "name"; currentIndex: Math.max(0, model.findIndex(t => t.id === indieTheme.themeId)); onActivated: indieTheme.themeId = model[index].id; Accessible.name: "Tema do IndieTonal" }
            Button { text: "Conexões"; visible: !hubMode; onClicked: { config.populate(); config.open() } }
            Button { text: "Áudio"; visible: !hubMode; onClicked: effects.open() }
            Button {
                id: settingsButton; objectName: "indieSettingsButton"; text: "Configurações ▾"; visible: !hubMode
                onClicked: settingsMenu.popup(settingsButton, 0, settingsButton.height)
                Menu {
                    id: settingsMenu
                    MenuItem { objectName: "indieGraphicsItem"; text: "Configurações gráficas…"; onTriggered: indieGraphics.open() }
                    MenuItem { objectName: "indieLyricSourcesItem"; text: "Escolher fontes das letras das músicas…"; onTriggered: indieLyricSources.open() }
                    MenuItem { objectName: "indieDevLogItem"; text: "Logs dev…"; onTriggered: indieDevLog.open() }
                    Menu {
                        objectName: "indieBackupMenu"
                        title: "Backup"
                        MenuItem { objectName: "indieBackupSync"; text: "Fazer backup e sincronizar agora"; onTriggered: indieBackup.run("sync") }
                        MenuItem { objectName: "indieBackupConfigure"; text: "Configurar backup no Google Drive…"; onTriggered: indieBackup.run("configure") }
                        MenuItem { objectName: "indieBackupExport"; text: "Exportar backup para arquivo…"; onTriggered: indieBackup.run("export") }
                        MenuItem { objectName: "indieBackupRestore"; text: "Restaurar backup de arquivo…"; onTriggered: indieBackup.run("restore") }
                    }
                }
            }
            Personal.ActionIcon {symbol:"chart";description:"Estatísticas";visible:!hubMode;onClicked:window.openMusic(false,1)}
            Button { text: "Sua música"; visible: !hubMode; onClicked: window.openMusic() }
            Button { text: "Arquivo"; visible: !hubMode; onClicked: filePicker.open() }
            Button { text: "Sobre"; onClicked: updates.open() }
        }
        Label { visible: notice !== ""; text: notice; color: "#ffbf78"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        ColumnLayout {
            visible: hubMode; Layout.fillWidth: true; Layout.fillHeight: true; spacing: 22
            Label { text: "Sua música. Outros caminhos para descobrir."; font.pixelSize: 26 }
            Label { text: "Escolha um player. Cada um mantém suas conexões e seu processo."; color: "#9eaebc" }
            RowLayout {
                Layout.fillWidth: true; spacing: 20
                Rectangle {
                    color: "#183329"; radius: 16; Layout.fillWidth: true; height: 250
                    ColumnLayout {
                        anchors.fill: parent; anchors.margins: 26; spacing: 14
                        Label { text: "Tonalify"; font.pixelSize: 30; font.bold: true }
                        Label { text: "Spotify"; font.pixelSize: 18; color: "#b2d0c1" }
                        Label { text: "Sua biblioteca, busca e reprodução atuais."; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Item { Layout.fillHeight: true }
                        Button { text: "Abrir Tonalify"; onClicked: hub.spotify() }
                    }
                }
                Rectangle {
                    color: "#153342"; radius: 16; Layout.fillWidth: true; height: 250
                    ColumnLayout {
                        anchors.fill: parent; anchors.margins: 26; spacing: 14
                        Label { text: "IndieTonal"; font.pixelSize: 30; font.bold: true }
                        Label { text: "Fontes abertas e sua coleção"; font.pixelSize: 18; color: "#b2d0de" }
                        Label { text: "Audius, discografias, shows e bibliotecas próprias."; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Item { Layout.fillHeight: true }
                        Button { text: "Explorar IndieTonal"; onClicked: hub.indie() }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TextField { id: hubQuery; Layout.fillWidth: true; placeholderText: "Uma banda para descobrir outras gravações"; onAccepted: hub.indie(text) }
                Button { text: "Explorar"; onClicked: hub.indie(hubQuery.text) }
            }
            Label { text: "O hub pode ficar aberto enquanto você usa os players. Reprodução e resultados mantêm a identificação da fonte."; color: "#9eaebc"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Item { Layout.fillHeight: true }
        }
        RowLayout {
            visible: !hubMode; Layout.fillWidth: true
            TextField { id: search; objectName: "indieSearch"; text: initialQuery; Layout.fillWidth: true; placeholderText: "Artista, música ou show"; onAccepted: {music.rememberSearch(text);catalog.search(text, selectedProvider)} }
            ComboBox { id: sources; Layout.preferredWidth: 190; model: ["Todas as fontes", "Audius", "MusicBrainz", "Internet Archive", "Aadam Jacobs", "Live Music Archive", "Jamendo", "OpenSubsonic"]; onActivated: { selectedProvider = currentIndex === 0 ? "all" : currentText; catalog.search(search.text, selectedProvider) } }
            Button { text: "Buscar"; onClicked: {music.rememberSearch(search.text);catalog.search(search.text, selectedProvider)} }
        }
        RowLayout {visible:!hubMode&&!search.text.length;Layout.fillWidth:true
            Label{text:"Buscas recentes";font.bold:true}
            ComboBox{id:recent;Layout.fillWidth:true;model:music.searches;onActivated:{search.text=currentText;music.rememberSearch(currentText);catalog.search(currentText,selectedProvider)}}
            Button{text:"Limpar";onClicked:music.forgetSearch("")}
        }
        RowLayout {
            visible: !hubMode; Layout.fillWidth: true
            Label { text: catalog.heading; textFormat: Text.PlainText; font.pixelSize: 22; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
            BusyIndicator { running: catalog.busy; visible: running; Layout.preferredWidth: 30; Layout.preferredHeight: 30 }
            Button { text: "Tentar novamente"; objectName: "retryCatalog"; visible: catalog.canRetry; enabled: !catalog.busy; onClicked: catalog.retryFailed() }
            Button { text: "Voltar à busca"; onClicked: catalog.search(search.text, selectedProvider) }
        }
        Label { visible: !hubMode; text: "Resultados são candidatos: versões, remixes e artistas homônimos permanecem separados. MusicBrainz informa a discografia e não fornece áudio."; color: "#9eaebc"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        RowLayout {
            visible: !hubMode && !catalog.inDetail; Layout.fillWidth: true; spacing: 3
            Repeater {
                model: [{kind:"all",label:"Todos"},{kind:"artist",label:"Artistas"},{kind:"album",label:"Álbuns / playlists"},{kind:"track",label:"Músicas"},{kind:"show",label:"Shows"},{kind:"demo",label:"Demos"},{kind:"recording",label:"Gravações"}]
                Button {
                    required property var modelData
                    text: modelData.label + " (" + catalog.items.filter(entry => window.kindMatches(entry, modelData.kind)).length + ")"
                    checkable: true; checked: selectedKind === modelData.kind
                    onClicked: selectedKind = modelData.kind
                }
            }
            Item { Layout.fillWidth: true }
        }
        Label { visible: !hubMode && catalog.liveStatus.length > 0; text: catalog.liveStatus; color: "#9fd8df"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        Label { visible: !hubMode && catalog.messages.length > 0; text: catalog.messages.join("\n"); color: "#d8b87d"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        ListView {
            id: results; objectName: "indieResults"; visible: !hubMode; Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; spacing: 6; model: catalog.items.filter(entry => catalog.inDetail || window.kindMatches(entry, selectedKind)); ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property var modelData
                width: results.width; height: 94; color: window.halloween ? indieTheme.current.card : "#1b222a"; radius: 8
                RowLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 12
                    Rectangle {
                        Layout.preferredWidth: 58; Layout.preferredHeight: 58; color: "#2a404f"; radius: 6
                        Image { id: coverImage; anchors.fill: parent; source: modelData.image || ""; sourceSize.width: 116; sourceSize.height: 116; fillMode: Image.PreserveAspectCrop; asynchronous: true }
                        Canvas { anchors.fill: parent; visible: window.halloween && modelData.kind !== "artist"; onVisibleChanged: requestPaint(); onPaint: { const c=getContext("2d"); c.reset(); c.strokeStyle="#b8a3a4"; c.globalAlpha=.75; c.lineWidth=1; let size=Math.min(width,height)*.55; for(let i=0;i<=6;i++){let a=i*Math.PI/12;c.beginPath();c.moveTo(0,0);c.lineTo(Math.cos(a)*size,Math.sin(a)*size);c.stroke()} for(let r=.3;r<=1;r+=.3){c.beginPath();for(let i=0;i<=6;i++){let a=i*Math.PI/12,x=Math.cos(a)*size*r,y=Math.sin(a)*size*r;i?c.lineTo(x,y):c.moveTo(x,y)}c.stroke()} } }
                        Label { visible: coverImage.status !== Image.Ready; anchors.centerIn: parent; text: modelData.kind === "show" ? "LIVE" : modelData.kind === "artist" ? "ART" : "♪"; color: "#9fd8df" }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Label { text: modelData.title || "Sem título"; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 16; font.bold: true; Layout.fillWidth: true }
                        Label { text: modelData.artist || ({artist:"Artista",album:"Álbum",track:"Música",show:"Show",playlist:"Playlist",release:"Edição"})[modelData.kind] || "Gravação"; textFormat: Text.PlainText; color: "#afbeca"; elide: Text.ElideRight; Layout.fillWidth: true }
                        Label { text: modelData.provider + " • " + (modelData.detail || ""); textFormat: Text.PlainText; color: "#67cddd"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                    Personal.ActionIcon {
                        symbol: "heart"
                        visible: ["artist", "album", "playlist"].indexOf(modelData.kind) >= 0
                        filled: { window.musicRevision; return music.collectionLiked(modelData) }
                        description: modelData.kind === "artist" ? (filled ? "Deixar de seguir neste aparelho" : "Seguir neste aparelho") : (filled ? "Remover dos favoritos deste aparelho" : "Favoritar neste aparelho")
                        onClicked: music.favoriteCollection(modelData)
                    }
                    Button { visible: modelData.kind !== "track"; text: modelData.kind === "artist" ? "Ver músicas / álbuns" : "Ver faixas / edições"; onClicked: catalog.open(modelData) }
                    Button { visible: modelData.playable === true; text: "Reproduzir"; onClicked: window.playItem(modelData) }
                    Personal.ActionIcon {symbol:"heart";filled:{window.musicRevision;return music.liked(modelData)} description:filled?"Remover das favoritas":"Favoritar música";visible:modelData.playable===true; onClicked: music.favorite(modelData) }
                    Button { visible: !!modelData.url; text: "Fonte"; onClicked: hub.external(modelData.url) }
                }
            }
            Label {
                anchors.centerIn: parent; width: Math.min(600, parent.width - 32)
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                visible: results.count === 0
                text: catalog.busy ? "Consultando a fonte… Aguarde as tentativas automáticas."
                      : catalog.canRetry ? "Não foi possível carregar esta página. Toque em Tentar novamente ou volte à busca para escolher outra fonte."
                      : catalog.inDetail ? "A fonte não retornou itens para esta página. Volte à busca para explorar outros resultados."
                      : selectedKind === "show" ? (catalog.liveStatus || "Selecione Todas as fontes ou Live Music Archive para buscar shows.")
                      : catalog.query.length > 1 ? "Nenhum resultado encontrado nesta consulta. Tente outro nome ou outra fonte."
                      : "Busque um artista ou escolha outra fonte."
                color: "#9eaebc"
            }
        }
        RowLayout {
            visible: !hubMode; Layout.fillWidth: true
            Label { text: catalog.items.length + " resultados carregados • não é uma comparação de exclusividade"; color: "#9eaebc"; Layout.fillWidth: true }
            Button { text: "Carregar mais"; visible: catalog.hasMore; enabled: !catalog.busy && !catalog.canRetry; onClicked: catalog.more() }
        }
        Rectangle {
            visible: !hubMode; Layout.fillWidth: true; height: 94; color: window.halloween ? indieTheme.current.panel : "#202b34"; radius: 10
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 12; spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    Image { source:music.current.image || ""; Layout.preferredWidth:44; Layout.preferredHeight:44; fillMode:Image.PreserveAspectFit; asynchronous:true; sourceSize.width:88; sourceSize.height:88; MouseArea { anchors.fill:parent; onClicked:window.openMusic(true) } }
                    Label { text:music.current.title || "Escolha uma música"; elide:Text.ElideRight; Layout.fillWidth:true; MouseArea { anchors.fill:parent; cursorShape:Qt.PointingHandCursor; onClicked:window.openMusic(true) } }
                    Personal.ActionIcon {symbol:"heart";filled:{window.musicRevision;return music.liked(music.current)} description:filled?"Remover das favoritas":"Favoritar música"; enabled:!!music.current.title; onClicked:music.favorite(music.current) }
                    Personal.ActionIcon {symbol:"prev";description:"Anterior";accentInk:indieTheme.current.accent;enabled: queueIndex > 0; onClicked: playAt(queueIndex - 1) }
                    Personal.ActionIcon {
                        objectName:"indiePlayButton"
                        symbol:audio.sourceFailed?"refresh":audio.localPlaying?"pause":"play"
                        description:audio.sourceFailed?"Tentar novamente":audio.localPlaying?"Pausar":"Reproduzir"
                        accentInk:indieTheme.current.accent;ink:window.halloween?indieTheme.current.accent:"#f4f6f8"
                        background:Item{Rectangle{anchors.fill:parent;radius:22;color:"#263240";visible:!window.halloween} Personal.EmberRing{anchors.fill:parent;visible:window.halloween}}
                        enabled:audio.localActive || restoredPending
                        onClicked: window.togglePlayback()
                    }
                    Personal.ActionIcon {symbol:"next";description:"Próxima";accentInk:indieTheme.current.accent;enabled: queueIndex >= 0 && queueIndex + 1 < playQueue.length; onClicked: playAt(queueIndex + 1) }
                    Button { text: "Parar"; enabled: audio.localActive || restoredPending; onClicked: stopPlayback() }
                    Slider { id: indieVolume; from: 0; to: 100; value: 60; Layout.preferredWidth: 110; onMoved: audio.setLocalVolume(Math.round(value)) }
                }
                Label { text: restoredPending ? ("Pronto para continuar" + (contextTitle ? " • " + contextTitle : "") + " • " + formatTime(restoredPositionMs) + (playQueue.length > 1 ? " • Fila " + (queueIndex + 1) + "/" + playQueue.length : "")) : audio.diagnostics; color: "#9eaebc"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                Slider { id: indieSeek; Layout.fillWidth: true; from: 0; to: Math.max(1, restoredPending ? (playerItem.durationMs || 1) : audio.durationMs); value: restoredPending ? restoredPositionMs : audio.positionMs; enabled: restoredPending ? ((playerItem.durationMs || 0) > 0) : (audio.localActive && audio.durationMs > 0); onMoved: { if (restoredPending) { restoredPositionMs = Math.round(value); savePlaybackMemory() } else { audio.seekLocal(Math.round(value)); savePlaybackMemory() } }
                    background: Rectangle { x: indieSeek.leftPadding; y: indieSeek.topPadding + indieSeek.availableHeight/2-height/2; width: indieSeek.availableWidth; height: 6; radius: 3; color: window.halloween ? "#52313b" : "#506070"
                        Rectangle { visible: !window.halloween;width: parent.width*indieSeek.visualPosition; height: parent.height; radius: 3; color: window.halloween ? "#db2838" : "#11afd1" }
                        Personal.BloodSurface { x:-thumbSize/2;trackInset:thumbSize/2;width:parent.width+thumbSize;height:44;y:parent.height/2-height/2;visible:window.halloween;progress:indieSeek.visualPosition;barHeight:6;showThumb:indieSeek.enabled;playing:audio.localPlaying;fillColor:indieTheme.current.seek.fill[0];endColor:indieTheme.current.seek.fill[1] }
                    }
                    handle: Canvas { id:indieHandle;visible:!window.halloween;x: indieSeek.leftPadding + indieSeek.visualPosition*(indieSeek.availableWidth-width); y: indieSeek.topPadding+indieSeek.availableHeight/2-height/2; width: 18; height: 18; onPaint: {const c=getContext("2d");c.reset();c.fillStyle=window.halloween?"#c52232":"#f4f6f8";c.beginPath();if(window.halloween){c.moveTo(9,0);c.bezierCurveTo(6,6,0,10,3,15);c.bezierCurveTo(6,19,12,19,15,15);c.bezierCurveTo(18,10,12,6,9,0)}else c.arc(9,9,7,0,Math.PI*2);c.closePath();c.fill()} Connections {target:indieTheme;function onChanged(){indieHandle.requestPaint()}} }
                }
            }
        }
    }
    FileDialog {
        id: filePicker; title: "Abrir áudio local no IndieTonal"
        nameFilters: ["Áudio (*.mp3 *.flac *.wav *.aac *.m4a *.ogg *.opus *.aiff *.iamf)", "Todos os arquivos (*)"]
        onAccepted: { contextTitle="";contextType="local";playerItem={provider:"Local",id:selectedFile.toString(),title:decodeURIComponent(selectedFile.toString().split('/').pop()),localFile:selectedFile.toString(),playable:true};playQueue=[playerItem];playAt(0) }
    }
    Dialog {
        id: config; title: "Conexões do IndieTonal"; anchors.centerIn: parent; width: Math.min(620,window.width-40); modal: true
        footer: RowLayout { Button { text: "Cancelar"; Layout.fillWidth: true; onClicked: config.reject() } Button { text: "Salvar"; Layout.fillWidth: true; onClicked: config.accept() } }
        function populate() { const c = catalog.configuration; jamendo.text = c.jamendoClientId; server.text = c.server; user.text = c.user; password.text = "" }
        onAccepted: { if (!catalog.configure({jamendoClientId:jamendo.text,server:server.text,user:user.text,password:password.text})) window.notice = "A conexão não foi salva. Confira os campos e os avisos da busca."; else { if (playerItem.provider === "OpenSubsonic") stopPlayback(); catalog.search(search.text, selectedProvider) } password.text = "" }
        onRejected: password.text = ""
        contentItem: ColumnLayout {
            spacing: 12
            Label { text: "Audius, MusicBrainz e Live Music Archive não precisam de login para estas consultas."; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            TextField { id: jamendo; Layout.fillWidth: true; placeholderText: "Jamendo: client ID próprio ativo" }
            Label { text: "OpenSubsonic / Navidrome / coleção Bandcamp"; font.bold: true }
            TextField { id: server; Layout.fillWidth: true; placeholderText: "https://seu-servidor ou https://bandcamp.com/api/subsonic" }
            TextField { id: user; Layout.fillWidth: true; placeholderText: "Usuário da biblioteca" }
            TextField { id: password; Layout.fillWidth: true; placeholderText: "Senha / credencial Subsonic (vazio mantém a atual)"; echoMode: TextInput.Password }
            Label { text: "Credenciais ficam no cofre do Windows, separadas do Spotify. Use as credenciais Subsonic geradas nas configurações do Bandcamp, não a senha principal."; wrapMode: Text.WordWrap; color: "#afbeca"; Layout.fillWidth: true }
            Button { text: "Remover conexão da biblioteca"; onClicked: { if (playerItem.provider === "OpenSubsonic") stopPlayback(); catalog.clearLibraryCredentials(); config.populate(); catalog.search(search.text, selectedProvider) } }
        }
    }
    Dialog {
        id: effects; title: "Áudio do IndieTonal"; anchors.centerIn: parent; modal: true; width: 620; height: Math.min(680,window.height-40)
        footer: Button { text: "Fechar"; onClicked: effects.close() }
        contentItem: ScrollView {
            id: effectsScroll
            clip: true; contentWidth: availableWidth
            ColumnLayout {
                width: effectsScroll.availableWidth; spacing: 8
                CheckBox { text: "Equalizador de 10 bandas"; checked: audio.settings.eqEnabled; onToggled: audio.setSetting("eqEnabled",checked) }
                ComboBox { model: ["Flat","Rock","Pop","Clássica","Eletrônica","Vocal"]; onActivated: audio.applyPreset(currentText) }
                Repeater {
                    model: [31,62,125,250,500,1000,2000,4000,8000,16000]
                    RowLayout {
                        required property int index
                        required property int modelData
                        Layout.fillWidth: true
                        Label { text: modelData + " Hz"; Layout.preferredWidth: 70 }
                        Slider { from: -12; to: 12; stepSize: 0.5; value: audio.settings.eq[index]; Layout.fillWidth: true; onMoved: audio.setEqBand(index,value) }
                        Label { text: Number(audio.settings.eq[index]).toFixed(1) + " dB"; Layout.preferredWidth: 65 }
                    }
                }
                Label { text: "Graves" }
                Slider { from: 0; to: 12; stepSize: 0.5; value: audio.settings.bass; Layout.fillWidth: true; onMoved: audio.setSetting("bass",value) }
                CheckBox { text: "Compressor"; checked: audio.settings.compressor; onToggled: audio.setSetting("compressor",checked) }
                CheckBox { text: "Normalização (ReplayGain / análise de arquivos locais)"; checked: audio.settings.normalization; onToggled: audio.setSetting("normalization",checked) }
                Label { text: "Alvo de loudness para arquivos locais: " + Number(audio.settings.targetLufs).toFixed(1) + " LUFS" }
                Slider { from: -24; to: -10; stepSize: 0.5; value: audio.settings.targetLufs; Layout.fillWidth: true; onMoved: audio.setSetting("targetLufs",value) }
                Label { text: "Limitador de picos de amostra: " + Number(audio.settings.ceilingDb).toFixed(1) + " dBFS" }
                Slider { from: -6; to: -0.1; stepSize: 0.1; value: audio.settings.ceilingDb; Layout.fillWidth: true; onMoved: audio.setSetting("ceilingDb",value) }
                CheckBox { text: "HRTF para fones"; checked: audio.settings.spatial === "hrtf"; onToggled: audio.setSetting("spatial",checked?"hrtf":"original") }
                Label { text: audio.sourceIamf ? "IAMF: renderização binaural ativa" : "IAMF binaural disponível para arquivos locais compatíveis"; visible: audio.iamfAvailable; color: "#afbeca" }
                Label { text: "Streams usam buffer de leitura e o mesmo DSP nativo. A análise completa de loudness fica disponível para arquivos locais; não se analisa toda a música antes de iniciar um stream."; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                Button { text: "Restaurar áudio"; onClicked: audio.reset() }
            }
        }
    }
    Personal.GraphicsSettingsDialog { id: indieGraphics; musicVolume: audio && audio.localPlaying ? Math.round(indieVolume.value) : 0; parent: Overlay.overlay }
    Personal.LyricSourcesDialog { id: indieLyricSources; parent: Overlay.overlay; companionController: music }
    Personal.DevLogDialog { id: indieDevLog; objectName: "indieDevLogDialog"; parent: Overlay.overlay }
}
