import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "qrc:/companion/qml/companion" as Personal
import "qrc:/companion/qml/companion/LyricView.js" as LyricView

// Letra da faixa que está tocando (App.lyrics, do LRCLIB). Na letra sincronizada a linha atual fica em
// destaque, a lista acompanha a música e um clique numa linha pula para ela.
Item {
    id: root

    property var route              // a letra segue a faixa que toca, não a rota
    signal artistRequested(string artistId)
    signal albumRequested(string albumId)
    property color tint: Theme.elevated
    property int current: -1
    property bool follow: true      // acompanha a música; para por alguns segundos quando a pessoa rola
    readonly property int status: App.lyrics.status
    readonly property bool synced: status === Lyrics.Synced
    // Destaca a linha um pouco antes: a posição do Spotify chega com o atraso da rede.
    readonly property int lead: 0
    readonly property var translationLines: App.music.lines
    readonly property bool translationMatches: {
        if (App.music.current.uri !== App.player.trackUri || translationLines.length !== App.lyrics.lines.length || !translationLines.length)
            return false
        const original = App.lyrics.lines
        for (let i = 0; i < original.length; ++i)
            if (original[i].text !== translationLines[i].text || original[i].time !== translationLines[i].time)
                return false
        return true
    }
    readonly property bool hasTranslation: translationMatches && translationLines.some(row => !!row.translation)
    // 0.24.0: três modos (Original, Original + tradução, Só tradução) salvos para todos os apps.
    readonly property string viewMode: App.music.lyricViewMode || "original"
    readonly property bool wantsTranslation: viewMode !== "original"
    readonly property var translationInfo: translationMatches ? App.music.translationInfo : ({})
    readonly property int shownCurrent: translationMatches ? LyricView.activeIndex(translationLines, current, viewMode, translationInfo) : current
    function rowAt(i) { return translationMatches ? translationLines[i] : App.lyrics.lines[i] }
    property string requestedTranslation: ""
    function translateCurrent() {
        if (!wantsTranslation || !(synced || status === Lyrics.Plain) || App.music.busy) return
        const key = App.player.trackUri + "|" + App.lyrics.lines.map(row => row.time+":"+row.text).join("\n")
        if (requestedTranslation === key) return
        if (App.music.useDisplayedLyrics(App.player.trackUri, App.lyrics.lines, App.lyrics.providerId, App.lyrics.providerLabel)) {
            requestedTranslation = key
            App.music.translate("auto")
        }
    }

    Component.onCompleted: {
        App.lyrics.active = true
        root.updateTint()
        root.sync()
        Qt.callLater(root.translateCurrent)
    }
    Component.onDestruction: {App.lyrics.active=false;if(App.audio)App.audio.visualizerActive=false}
    function updateVisualizer(){if(App.audio)App.audio.visualizerActive=root.visible&&App.player.isPlaying&&(App.music.background==="Ondas"||App.music.background==="Espectro")}
    onVisibleChanged:updateVisualizer()

    function updateTint() {
        const url = App.player.coverUrl
        if (!url) {
            root.tint = Theme.elevated
            return
        }
        App.dominantColor(url, function(c) { if (url === App.player.coverUrl) root.tint = c })
    }

    // Acha a linha atual e agenda o timer para a próxima troca de linha (em vez de conferir sem parar).
    function sync() {
        if (!(root.synced || root.status===Lyrics.Plain) || !App.music.syncEnabled) {
            root.current = -1
            tick.stop()
            return
        }
        const pos = App.player.positionMs + App.music.syncOffset
        const i = root.translationMatches ? App.music.lineAt(App.player.positionMs) : App.lyrics.lineAt(pos)
        root.current = i
        const next = App.lyrics.lineTime(i + 1)
        if (App.player.isPlaying && next >= 0) {
            tick.interval = Math.max(30, next - pos + 5)
            tick.restart()
        } else {
            tick.stop()
        }
    }

    FileDialog{id:syncExport;fileMode:FileDialog.SaveFile;nameFilters:["Ajuste Tonal (*.json)"];onAccepted:App.music.exportSyncFeedback(selectedFile)}
    Timer { id: tick; onTriggered: root.sync() }
    Timer { id: resumeFollow; interval: 4000; onTriggered: root.follow = true }

    Connections {
        target: App.player
        function onPositionChanged() { root.sync() }
        function onStateChanged() { root.sync();root.updateVisualizer() }
        function onTrackChanged() { root.updateTint() }
    }
    Connections {
        target: App.lyrics
        function onChanged() {
            root.follow = true
            list.positionViewAtBeginning()
            root.sync()
            if (root.wantsTranslation) Qt.callLater(root.translateCurrent)
        }
    }
    Connections { target: App.music; function onChanged(){root.updateVisualizer()} function onLyricsChanged() { root.sync();if(root.wantsTranslation) Qt.callLater(root.translateCurrent) } function onLyricViewModeChanged() { if(root.wantsTranslation) Qt.callLater(root.translateCurrent) } }

    Rectangle {
        anchors.fill: parent
        color: Qt.darker(root.tint, 1.7)
        Behavior on color { ColorAnimation { duration: 400 } }
    }

    Rectangle {
        id: songHero
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        height: Math.min(210, root.height * 0.3)
        color: "transparent"
        RowLayout {
            anchors.fill: parent; anchors.margins: 20; spacing: 22
            Image { Layout.preferredHeight: parent.height; Layout.preferredWidth: parent.height; source: App.player.coverUrl; fillMode: Image.PreserveAspectFit; asynchronous: true; sourceSize.width: 420; sourceSize.height: 420 }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 8
                Label { text: qsTr("TOCANDO AGORA"); font.pixelSize: 11; color: Theme.textSecondary }
                Label { text: App.player.trackName || qsTr("Sua música"); textFormat: Text.PlainText; color:Theme.textPrimary; font.pixelSize: 28; font.bold: true; wrapMode: Text.Wrap; Layout.fillWidth: true; maximumLineCount: 2 }
                Label {
                    objectName:"lyricArtistLink";text:App.player.artistsText||"";textFormat:Text.PlainText;font.pixelSize:16
                    readonly property string artistId:App.player.artists.length>0?(App.player.artists[0].id||""):""
                    readonly property bool navigable:/^[A-Za-z0-9]{22}$/.test(artistId)
                    color:lyricArtistMouse.containsMouse&&navigable?Theme.accent:Theme.textPrimary;font.underline:lyricArtistMouse.containsMouse&&navigable
                    Layout.fillWidth:true;elide:Text.ElideRight
                    MouseArea{id:lyricArtistMouse;anchors.fill:parent;enabled:parent.navigable;hoverEnabled:true;cursorShape:enabled?Qt.PointingHandCursor:Qt.ArrowCursor;onClicked:root.artistRequested(parent.artistId)}
                }
                Label {
                    objectName:"lyricAlbumLink";text:App.player.albumName||"";textFormat:Text.PlainText
                    readonly property string albumId:/^spotify:album:[A-Za-z0-9]{22}$/.test(App.player.albumUri)?App.player.albumUri.substring(14):""
                    readonly property bool navigable:albumId.length===22
                    color:lyricAlbumMouse.containsMouse&&navigable?Theme.accent:Theme.textSecondary;font.underline:lyricAlbumMouse.containsMouse&&navigable
                    Layout.fillWidth:true;elide:Text.ElideRight
                    MouseArea{id:lyricAlbumMouse;anchors.fill:parent;enabled:parent.navigable;hoverEnabled:true;cursorShape:enabled?Qt.PointingHandCursor:Qt.ArrowCursor;onClicked:root.albumRequested(parent.albumId)}
                }
                RowLayout {
                    Personal.ActionIcon { symbol:"prev";description:qsTr("Anterior"); onClicked:App.player.previous() }
                    Personal.ActionIcon { symbol:App.player.isPlaying?"pause":"play";description:App.player.isPlaying ? qsTr("Pausar") : qsTr("Reproduzir"); onClicked: App.player.togglePlay() }
                    Personal.ActionIcon { symbol:"next";description:qsTr("Próxima"); onClicked:App.player.next() }
                    Personal.ActionIcon { symbol:"heart";filled:App.player.liked;description:qsTr("Favoritar música"); onClicked: App.player.toggleLike() }
                }
            }
        }
    }
    Column {
        id: translationBar
        anchors.top: songHero.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        spacing: 6

        // Cabeçalho da letra: só ícones. Alternadores ficam azuis quando ligados.
        Flow {
            width: parent.width
            spacing: 8
            Personal.ActionIcon {
                objectName: "refreshLyricsButton"
                symbol: "refresh"
                description: qsTr("Atualizar letra")
                enabled: root.status !== Lyrics.Loading
                onClicked: { root.requestedTranslation = ""; App.lyrics.reload() }
            }
            Personal.ActionIcon{symbol:"font";description:qsTr("Fontes e cores");onClicked:appearance.open()}
            Personal.ActionIcon{symbol:"expand";description:qsTr("Expandir letras em tela cheia");onClicked:fullscreen.present()}
            Personal.ActionIcon {
                objectName: "syncLyricsButton"
                symbol: "sync"
                accentInk: "#35a7ff"
                filled: App.music.syncEnabled
                description: App.music.syncEnabled ? qsTr("Sincronia ligada: desligar") : qsTr("Sincronia da letra: ligar")
                onClicked: App.music.syncEnabled = !App.music.syncEnabled
            }
            Personal.ActionIcon{objectName:"exportSyncButton";symbol:"save";description:qsTr("Baixar o ajuste de sincronia");onClicked:syncExport.open()}
            ComboBox{model:backdrop.modes;currentIndex:Math.max(0,model.indexOf(App.music.background));onActivated:App.music.background=currentText}
        }
        Personal.LyricModeSelector {
            id: modeSelector
            width: parent.width
            controller: App.music
            ink: Theme.textPrimary
            muted: Theme.textSecondary
            showSource: true
        }
        Label {
            width: parent.width
            visible: root.wantsTranslation
            text: root.translationMatches ? App.music.lyricStatus : qsTr("Traduzindo a letra exibida para português…")
            textFormat: Text.PlainText
            color: Theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        Label {
            width: parent.width
            visible: root.wantsTranslation && modeSelector.sourcesExpanded
            text: qsTr("Para traduzir, os versos vão sem os tempos ao MyMemory e, quando a cota gratuita do dia acaba, ao Google Tradutor. Traduções automáticas podem conter erros.")
            color: Theme.textSecondary
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }
    }

    Personal.LivingSceneOverlay{
        anchors.top: translationBar.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        themeId: Theme.themeId
        lyricMode: App.music.background
        playing: App.player.isPlaying
        active: root.visible && !fullscreen.visible
    }
    Personal.LyricBackdrop{id:backdrop;anchors.top:translationBar.bottom;anchors.bottom:parent.bottom;width:parent.width;mode:App.music.background;playing:App.player.isPlaying;active:root.visible&&!fullscreen.visible;metrics:App.audio ? App.audio.metrics : ({})}
    Personal.LyricStyleDialog{id:appearance;controller:App.music}
    Personal.LyricsFullscreen{id:fullscreen;refreshBusy:root.status===Lyrics.Loading;refreshAction:()=>{root.requestedTranslation="";App.lyrics.reload()};controller:App.music;verses:root.translationMatches ? root.translationLines : App.lyrics.lines;playing:App.player.isPlaying;position:App.player.positionMs;metrics:App.audio ? App.audio.metrics : ({})}
    ListView {
        id: list
        anchors.top: translationBar.bottom
        anchors.topMargin: 8
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 48
        anchors.rightMargin: 24
        visible: root.synced || root.status === Lyrics.Plain
        model: visible ? App.lyrics.lines : []
        reuseItems: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        topMargin: 16
        bottomMargin: height * 0.5          // deixa as últimas linhas subirem até a altura da linha atual
        ScrollBar.vertical: ThinScrollBar { }

        // Um highlight vazio faz a lista rolar com animação até a linha atual, mantendo-a a 30% da altura.
        currentIndex: root.shownCurrent
        highlight: Item { }
        highlightFollowsCurrentItem: true
        highlightMoveDuration: 450
        highlightMoveVelocity: -1
        highlightRangeMode: root.follow && root.synced ? ListView.ApplyRange : ListView.NoHighlightRange
        preferredHighlightBegin: height * 0.3
        preferredHighlightEnd: height * 0.3 + 48

        onMovementStarted: {
            root.follow = false
            resumeFollow.stop()
        }
        onMovementEnded: resumeFollow.restart()

        header: Label {
            width: ListView.view.width
            visible: root.status === Lyrics.Plain
            height: visible ? implicitHeight + 24 : 0
            text: qsTr("Esta letra não está sincronizada com a música.")
            color: Theme.textSecondary
            font.pixelSize: 14
        }

        delegate: Item {
            id: line
            required property var modelData
            required property int index

            readonly property var row: root.rowAt(index)
            readonly property bool shown: LyricView.rowVisible(row, root.viewMode, root.translationInfo)
            width: ListView.view.width
            visible: shown
            height: shown ? verse.implicitHeight + 12 : 0
            opacity: !App.music.syncEnabled || root.shownCurrent<0 || hover.containsMouse || index === root.shownCurrent ? 1
                     : index < root.shownCurrent ? 0.7 : 0.45
            Behavior on opacity { NumberAnimation { duration: 200 } }

            Column {
                id: verse
                width: parent.width
                y: 6
                spacing: 5
                Personal.StyledVerse {
                    objectName: "lyricMainLine"
                    appearance:App.music.lyricStyle;playing:App.player.isPlaying&&root.visible
                    width: parent.width - 24
                    text: LyricView.mainText(line.row, root.viewMode, root.translationInfo, root.synced)
                    opacity: LyricView.originalFallback(line.row, root.viewMode, root.translationInfo) ? 0.6 : 1
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                Personal.StyledVerse {
                    appearance:App.music.lyricStyle;translation:true;playing:App.player.isPlaying&&root.visible
                    objectName: "lyricTranslationLine"
                    width: parent.width - 24
                    text: root.translationMatches ? LyricView.secondText(line.row, root.viewMode, root.translationInfo) : ""
                    textFormat: Text.PlainText
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                }
            }

            MouseArea {
                id: hover
                anchors.fill: parent
                enabled: root.synced || root.status===Lyrics.Plain
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    App.music.useDisplayedLyrics(App.player.trackUri,App.lyrics.lines)
                    App.music.alignLyrics(line.index,App.player.positionMs)
                    root.sync()
                    root.follow = true
                }
            }
        }

        footer: Label {
            width: ListView.view.width
            visible: modeSelector.sourcesExpanded
            height: visible ? contentHeight + topPadding + bottomPadding : 0
            topPadding: 32
            bottomPadding: 16
            text: qsTr("Fonte: %1 · Fontes de letra e de tradução configuráveis em Fontes da letra (menu principal).").arg(App.lyrics.providerLabel || "LRCLIB")
            color: Theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    // Sem letra para mostrar: carregando, não achou, instrumental, erro ou nada tocando.
    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 96, 520)
        spacing: 12
        visible: !list.visible

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Theme.textPrimary
            font.pixelSize: 24
            font.weight: Font.Bold
            text: {
                switch (root.status) {
                case Lyrics.Loading: return qsTr("Procurando a letra…")
                case Lyrics.NotFound: return qsTr("Ainda não temos a letra desta música")
                case Lyrics.Instrumental: return qsTr("♪ Esta música é instrumental")
                case Lyrics.Error: return qsTr("Não consegui buscar a letra")
                default: return qsTr("Toque uma música para ver a letra")
                }
            }
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            font.pixelSize: 14
            visible: text !== ""
            text: root.status === Lyrics.NotFound
                  ? qsTr("As letras vêm do LRCLIB (lrclib.net), um acervo aberto mantido por voluntários.")
                  : root.status === Lyrics.Error ? qsTr("Confira a conexão e tente de novo.") : ""
        }
        Chip {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.status === Lyrics.Error
            text: qsTr("Tentar de novo")
            onClicked: App.lyrics.retry()
        }
    }
}
