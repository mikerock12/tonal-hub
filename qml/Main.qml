import QtCore
import QtQuick
import QtQuick.Controls
import "qrc:/companion/qml/companion" as Personal

ApplicationWindow {
    id: window
    property alias audioEffectsController: audioPanel
    function openJam(){if(jamLoader.item)jamLoader.item.present();else jamLoader.setSource("qrc:/companion/qml/companion/JamDialog.qml",{controller:App.jam})}
    Loader{id:jamLoader;onLoaded:item.present()}
    Loader{parent:Overlay.overlay;width:Math.min(420,window.width-48);height:item?item.height:0;anchors.left:parent.left;anchors.leftMargin:24;anchors.bottom:parent.bottom;anchors.bottomMargin:118;z:1000;Component.onCompleted:setSource("qrc:/companion/qml/companion/JamToast.qml",{controller:App.jam})}
    function openMusic(){if(musicLoader.item)musicLoader.item.open();else musicLoader.setSource("qrc:/companion/qml/companion/MusicPanel.qml",{controller:App.music,audioEngine:App.audio,textPlaylistAvailable:true,externalLyrics:true,mixController:App.listeningMix,transportPlayer:App.player})}
    function openStatistics(){window.openMusic();if(musicLoader.item)musicLoader.item.section=1;else pendingMusicAction="stats"}
    // Backup só pelo menu principal: janelas próprias, sem abrir o painel Sua música.
    Personal.BackupActions { id: backupActions; controller: App.music }
    property string pendingMusicAction:""
    property string pendingTextPlaylistId:""
    function openTextPlaylist(id){pendingTextPlaylistId=id || "";if(!textPlaylistLoader.active)textPlaylistLoader.active=true;else if(textPlaylistLoader.item){if(pendingTextPlaylistId)textPlaylistLoader.item.resume(pendingTextPlaylistId);else textPlaylistLoader.item.fresh()}}
    Loader {id:textPlaylistLoader;active:false;sourceComponent:Component {TextPlaylistDialog {controller:App.textPlaylist}} onLoaded:{if(window.pendingTextPlaylistId)item.resume(window.pendingTextPlaylistId);else item.fresh()}}
    Connections {target:textPlaylistLoader.item;function onAuthorizationRequested(){App.auth.login()}function onLocalPlaylistRequested(id){window.openMusic();if(musicLoader.item){musicLoader.item.section=0;musicLoader.item.selectLibrary(id)}}}
    Connections {target:App.textPlaylist;function onSpotifyChanged(){Playlists.listChanged()}}
    Loader { id: musicLoader; onLoaded: {item.open();if(window.pendingMusicAction==="stats")item.section=1;window.pendingMusicAction=""} }
    Binding { target: musicLoader.item; property: "position"; value: App.player.positionMs; when: !!musicLoader.item }
    Binding { target: musicLoader.item; property: "playing"; value: App.player.isPlaying && App.player.playingHere; when: !!musicLoader.item }
    Binding { target: musicLoader.item; property: "themeTokens"; value: Theme.palette; when: !!musicLoader.item }
    Connections { target: musicLoader.item; function onClosed(){App.music.requestHomeAlbums()} function onHomeRequested(){Nav.go("home")} function onLyricsRequested(){Nav.go("lyrics")} function onArtistRequested(artistId){musicLoader.item.close();Nav.go("artist",{id:artistId})} function onAlbumRequested(albumId){musicLoader.item.close();Nav.go("album",{id:albumId})} function onJamRequested(){window.openJam()} function onTextPlaylistRequested(){musicLoader.item.close();window.openTextPlaylist("")} function onTextPlaylistResume(id){musicLoader.item.close();window.openTextPlaylist(id)} function onDiscover(artist){Nav.go("search",{query:artist})} function onTogglePlayback(){App.player.togglePlay()} function onPreviousRequested(){App.player.previous()} function onNextRequested(){App.player.next()} }

    width: 1280
    height: 820
    minimumWidth: 900
    minimumHeight: 600
    // Fica oculta até WindowMemory restaurar posição, tamanho e estado (maximizada ou não).
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint
    color: Theme.windowBg
    // Moldura própria (src/WindowFrame.h) e janela que reabre como foi fechada.
    menuBar: Personal.WindowTitleBar { window: window; color: Theme.windowBg; ink: Theme.textPrimary; hover: Theme.rowHover; pressed: Theme.tileHover }
    Personal.WindowMemory { window: window }
    title: App.player.hasTrack && App.player.isPlaying
           ? App.player.trackName + " • " + App.player.artistsText
           : "Tonalify"

    palette.toolTipBase: Theme.elevatedHover
    palette.toolTipText: Theme.textPrimary
    palette.dark: Theme.elevatedHover
    palette.window: Theme.panel
    palette.windowText: Theme.textPrimary
    palette.text: Theme.textPrimary
    palette.base: Theme.elevated
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.textOnAccent
    // Itens de menu do estilo Basic: o fundo em foco usa light/midlight (o padrão é quase branco).
    palette.light: Theme.rowHover
    palette.midlight: Theme.tileHover
    palette.placeholderText: Theme.textMuted

    Settings {
        id: settings
        category: "window"
        property real libraryWidth: 320
    }

    // ------------------------------------------------------------ login
    Loader {
        anchors.fill: parent
        active: !App.auth.authenticated && !App.audio.localActive
        sourceComponent: LoginPage { }
    }

    // ------------------------------------------------------------ app
    Item {
        id: shell
        anchors.fill: parent
        visible: App.auth.authenticated || App.audio.localActive

        // Botões laterais do mouse (voltar/avançar). Fica por baixo de tudo:
        // os outros MouseAreas só aceitam o botão esquerdo, então esses cliques chegam aqui.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.BackButton | Qt.ForwardButton
            onClicked: (e) => {
                if (e.button === Qt.BackButton) Nav.back()
                else Nav.forward()
            }
        }

        TopBar {
            id: topBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: Theme.topBarHeight
            onStatisticsRequested: window.openStatistics()
            onBackupActionRequested: (action) => backupActions.run(action)
            onAboutRequested: aboutDialog.open()
            onAudioSettingsRequested: audioPanel.open()
            onMusicRequested:{window.openMusic();if(musicLoader.item)musicLoader.item.section=0}
        }

        LibraryPanel {
            id: library
            anchors.left: parent.left
            anchors.leftMargin: Theme.gap
            anchors.top: topBar.bottom
            anchors.bottom: playerBar.top
            width: collapsed ? 72 : Math.max(280, Math.min(480, settings.libraryWidth))
            collapsed: settings.libraryWidth < 200
            onToggleCollapse: settings.libraryWidth = collapsed ? 320 : 72
        }

        // Alça para redimensionar a biblioteca
        MouseArea {
            id: libraryHandle
            x: library.x + library.width
            width: Theme.gap
            anchors.top: library.top
            anchors.bottom: library.bottom
            hoverEnabled: true
            cursorShape: Qt.SizeHorCursor
            property real startX: 0
            property real startWidth: 0
            onPressed: (e) => { startX = mapToItem(shell, e.x, 0).x; startWidth = library.width }
            onPositionChanged: (e) => {
                if (!pressed) return
                const dx = mapToItem(shell, e.x, 0).x - startX
                settings.libraryWidth = startWidth + dx
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1
                height: parent.height
                color: Theme.textMuted
                opacity: parent.containsMouse || parent.pressed ? 0.6 : 0
            }
        }

        Rectangle {
            id: mainPanel
            anchors.left: libraryHandle.right
            anchors.right: rightPanel.visible ? rightPanel.left : parent.right
            anchors.rightMargin: Theme.gap
            anchors.top: topBar.bottom
            anchors.bottom: playerBar.top
            radius: Theme.radiusPanel
            color: Theme.panel
            clip: true

            Rectangle {
                id: rateLimitBanner
                property string liveMessage: App.api.rateLimited ? App.api.rateLimitMessage : ""
                visible: App.auth.authenticated && App.api.rateLimited && liveMessage !== ""
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: visible ? rateRow.implicitHeight + 16 : 0
                color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.14)
                Timer {
                    interval: 1000
                    repeat: true
                    running: App.auth.authenticated && App.api.rateLimited
                    onTriggered: rateLimitBanner.liveMessage = App.api.refreshRateLimitMessage()
                }
                Connections {
                    target: App.api
                    function onRateLimitedChanged() { rateLimitBanner.liveMessage = App.api.rateLimitMessage }
                }
                Row {
                    id: rateRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 14
                    spacing: 12
                    Column {
                        width: Math.max(120, parent.width - switchClientBtn.width - 12)
                        spacing: 2
                        Label {
                            width: parent.width
                            text: rateLimitBanner.liveMessage
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Label {
                            width: parent.width
                            text: qsTr("O motor de áudio e os itens já carregados nesta sessão continuam disponíveis.")
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }
                    PillButton {
                        id: switchClientBtn
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Trocar Client ID")
                        primary: false
                        onClicked: App.auth.logout()
                    }
                }
            }

            Loader {
                id: pageLoader
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: rateLimitBanner.visible ? rateLimitBanner.bottom : parent.top
                anchors.bottom: parent.bottom
                sourceComponent: {
                    if(!App.auth.authenticated && App.audio.localActive) return localAudioPage
                    switch (Nav.current.page) {
                    case "search": return searchPage
                    case "playlist":
                    case "album":
                    case "liked": return collectionPage
                    case "artist": return artistPage
                    case "lyrics": return lyricsPage
                    case "setlists": return setlistsPage
                    default: return homePage
                    }
                }
            }

            Binding {
                target: pageLoader.item
                property: "route"
                value: Nav.current
                when: pageLoader.status === Loader.Ready
            }
            Connections {
                target: pageLoader.item
                ignoreUnknownSignals: true
                function onArtistRequested(artistId) { Nav.go("artist", {id: artistId}) }
                function onAlbumRequested(albumId) { Nav.go("album", {id: albumId}) }
            }
        }

        RightPanel {
            id: rightPanel
            visible: Nav.rightPanel !== ""
            anchors.right: parent.right
            anchors.rightMargin: Theme.gap
            anchors.top: topBar.bottom
            anchors.bottom: playerBar.top
            width: Math.min(380, Math.max(300, window.width * 0.24))
        }

        PlayerBar {
            id: playerBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Theme.playerBarHeight
        }

    }

    Component { id: homePage; HomePage { } }
    Component { id: searchPage; SearchPage { } }
    Component { id: collectionPage; CollectionPage { } }
    Component { id: artistPage; ArtistPage { } }
    Component { id: lyricsPage; LyricsPage { } }
    Component { id: setlistsPage; SetlistsPage { } }
    Component {
        id: localAudioPage
        Item {
            property var route
            Label {
                anchors.centerIn: parent
                width: parent.width - 48
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: App.audio.localName + "\n\n" + qsTr("Use a barra de reprodução. Ctrl+E abre os efeitos e arquivos locais.")
                color: Theme.textPrimary
                font.pixelSize: 18
            }
        }
    }

    AudioEffectsPanel { id: audioPanel }
    Button {
        visible: !App.auth.authenticated && !App.audio.localActive
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 24
        text: qsTr("Sobre")
        onClicked: aboutDialog.open()
    }
    ModalDialog {
        id: aboutDialog
        objectName: "aboutDialog"
        title: qsTr("Sobre o Tonalify")
        Label {
            width: parent.width
            color: Theme.textPrimary
            font.pixelSize: 16
            text: qsTr("Versão %1").arg(Qt.application.version)
        }
        Label {
            width: parent.width
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
            text: qsTr("Projeto original de Matheus Nunes (natheus). Tonal Hub mantido por Maicon Nunes (mikerock12). Licença MIT.")
        }
        Label {
            width: parent.width
            visible: !!desktopUpdate.status
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
            text: desktopUpdate.status
        }
        Label {
            width: parent.width
            visible: !!desktopUpdate.releaseNotes
            color: Theme.textPrimary
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: desktopUpdate.releaseNotes
        }
        Label {
            width: parent.width
            visible: typeof graphicsSafety !== "undefined"
            color: graphicsSafety && graphicsSafety.fallback ? "#f0b44c" : Theme.textSecondary
            wrapMode: Text.WordWrap
            text: typeof graphicsSafety === "undefined" ? "" :
                  qsTr("Desenho da tela: %1%2").arg(graphicsSafety.activeApi || qsTr("Direct3D"))
                  .arg(graphicsSafety.fallback ? qsTr(" (o DirectX falhou neste PC)") : "")
        }
        Button {
            visible: typeof graphicsSafety !== "undefined" && graphicsSafety.fallback
            text: qsTr("Tentar DirectX de novo na próxima abertura")
            onClicked: graphicsSafety.retryDirectX()
        }
        Button {
            visible: !desktopUpdate.installed && !!desktopUpdate.availableVersion
            text: qsTr("Abrir downloads do portal")
            onClicked: Qt.openUrlExternally("https://softwares.smellsliketech.com.br")
        }
        buttons: [
            PillButton {
                primary: !desktopUpdate.availableVersion
                enabled: !desktopUpdate.busy
                text: qsTr("Verificar atualização")
                onClicked: desktopUpdate.check()
            },
            PillButton {
                visible: desktopUpdate.installed && !!desktopUpdate.availableVersion
                enabled: !desktopUpdate.busy
                text: qsTr("Atualizar e reiniciar")
                onClicked: desktopUpdate.ready ? desktopUpdate.install() : desktopUpdate.download()
            }
        ]
    }
    Rectangle {
        id: updateNotice
        visible: false
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 22
        z: 20
        width: 388
        height: updateText.implicitHeight + updateActions.height + 38
        radius: 10
        color: Theme.elevated
        border.color: Theme.divider
        Column {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10
            Label {
                id: updateText
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.textPrimary
                textFormat: Text.PlainText
                text: qsTr("Versão %1 disponível").arg(desktopUpdate.availableVersion) + "\n" + desktopUpdate.releaseNotes
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            Row {
                id: updateActions
                spacing: 10
                Button { text: qsTr("Ver atualização"); onClicked: { updateNotice.visible = false; aboutDialog.open() } }
                Button { text: qsTr("Agora não"); onClicked: updateNotice.visible = false }
            }
        }
        Connections {
            target: desktopUpdate
            function onUpdateAvailable() { updateNotice.visible = !aboutDialog.opened }
        }
    }
    Button {
        visible: !App.auth.authenticated && !App.audio.localActive
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 24
        text: qsTr("Áudio e arquivos locais…")
        onClicked: audioPanel.open()
    }

    // ------------------------------------------------------------ atalhos
    Shortcut { sequence: "Ctrl+E"; onActivated: audioPanel.open() }
    Shortcut { sequence: "Space"; enabled: App.auth.authenticated || App.audio.localActive; onActivated: App.player.togglePlay() }
    Shortcut { sequence: "Ctrl+Right"; onActivated: App.player.next() }
    Shortcut { sequence: "Ctrl+Left"; onActivated: App.player.previous() }
    Shortcut { sequence: "Ctrl+Up"; onActivated: App.player.setVolume(App.player.volume + 10) }
    Shortcut { sequence: "Ctrl+Down"; onActivated: App.player.setVolume(App.player.volume - 10) }
    Shortcut { sequences: ["Ctrl+L", "Ctrl+K"]; onActivated: topBar.focusSearch() }
    Shortcut { sequence: "Alt+Left"; onActivated: Nav.back() }
    Shortcut { sequence: "Alt+Right"; onActivated: Nav.forward() }

    // ------------------------------------------------------------ menu de faixa
    DarkMenu {
        id: trackMenu
        // { uri, name, albumId, artists: [{id, name}], removeFromPlaylist?: function }
        property var track: ({})

        DarkMenuItem {
            text: qsTr("Adicionar à fila")
            onTriggered: App.player.insertInQueue(trackMenu.track, 2)
        }
        DarkMenuItem {
            text: qsTr("Colocar como próxima da fila")
            onTriggered: App.player.insertInQueue(trackMenu.track, 1)
        }
        DarkMenuItem {
            text: qsTr("Colocar como última da fila")
            onTriggered: App.player.insertInQueue(trackMenu.track, 0)
        }
        DarkMenu {
            id: addToPlaylistMenu
            title: qsTr("Adicionar à playlist")

            DarkMenuItem {
                text: qsTr("Nova playlist")
                onTriggered: Playlists.createWithTracks([trackMenu.track.uri])
            }
            MenuSeparator {
                contentItem: Rectangle { implicitHeight: 1; color: Theme.divider }
            }
            // As playlists entram depois dos dois itens fixos acima.
            Instantiator {
                model: Playlists.editable
                delegate: DarkMenuItem {
                    required property var modelData
                    text: modelData.name
                    onTriggered: Playlists.addTracks(modelData, [trackMenu.track.uri])
                }
                onObjectAdded: (index, object) => addToPlaylistMenu.insertItem(index + 2, object)
                onObjectRemoved: (index, object) => addToPlaylistMenu.removeItem(object)
            }
        }
        DarkMenuItem {
            text: qsTr("Remover desta playlist")
            visible: !!trackMenu.track.removeFromPlaylist
            height: visible ? implicitHeight : 0
            onTriggered: trackMenu.track.removeFromPlaylist()
        }
        DarkMenuItem {
            text: qsTr("Ir para o artista")
            enabled: !!(trackMenu.track.artists && trackMenu.track.artists.length > 0 && trackMenu.track.artists[0].id)
            onTriggered: Nav.go("artist", { id: trackMenu.track.artists[0].id })
        }
        DarkMenuItem {
            text: qsTr("Ir para o álbum")
            enabled: !!trackMenu.track.albumId
            onTriggered: Nav.go("album", { id: trackMenu.track.albumId })
        }
        DarkMenuItem {
            text: qsTr("Copiar link da música")
            onTriggered: {
                App.copyToClipboard("https://open.spotify.com/track/" + Theme.idFromUri(trackMenu.track.uri))
                Nav.toast(qsTr("Link copiado"))
            }
        }
    }

    // ------------------------------------------------------------ permissão para editar playlists
    // Quem entrou antes de o Tonal pedir playlist-modify-private autoriza de novo, sem sair da conta.
    ModalDialog {
        id: permissionDialog
        title: qsTr("Autorizar a edição de playlists")
        onClosed: {
            if (App.auth.busy) App.auth.cancelLogin()
            Playlists.pending = null
        }

        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            color: Theme.textSecondary
            font.pixelSize: 14
            text: App.auth.busy
                  ? qsTr("Confirme no navegador. Esta janela fecha sozinha quando o Spotify responder.")
                  : qsTr("Para criar e editar playlists, o Spotify precisa que você autorize o Tonal de novo, agora com acesso às suas playlists privadas. O navegador vai abrir na página de autorização: é só confirmar.")
        }
        Label {
            visible: App.auth.lastError !== ""
            width: parent.width
            wrapMode: Text.WordWrap
            color: Theme.danger
            font.pixelSize: 13
            text: App.auth.lastError
        }

        buttons: [
            PillButton {
                primary: false
                text: App.auth.busy ? qsTr("Cancelar") : qsTr("Agora não")
                onClicked: permissionDialog.close()
            },
            PillButton {
                visible: !App.auth.busy
                text: qsTr("Autorizar")
                onClicked: App.auth.login()
            }
        ]
    }

    Connections {
        target: Playlists
        function onPermissionNeeded() { permissionDialog.open() }
        function onTextImportRequested() {window.openTextPlaylist("")}
    }
    Connections {
        target: App.auth
        function onGrantedScopesChanged() {
            if (!App.auth.canEditPlaylists || !permissionDialog.opened) return
            Playlists.runPending()
            permissionDialog.close()
        }
    }

    Connections {
        target: Nav
        function onTrackMenuRequested(track, item, x, y) {
            trackMenu.track = track
            trackMenu.popup(item, x, y)
        }
        function onToast(text) { toast.show(text) }
    }

    // ------------------------------------------------------------ toast
    Connections {
        target: App.player
        function onMessage(text) { toast.show(text) }
    }

    Rectangle {
        id: toast
        property string text
        function show(t) { text = t; opacity = 1; toastTimer.restart() }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.playerBarHeight + 24
        width: toastLabel.implicitWidth + 32
        height: 40
        radius: 8
        color: Theme.textPrimary
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Label {
            id: toastLabel
            anchors.centerIn: parent
            text: toast.text
            color: "black"
            font.pixelSize: 14
        }
        Timer { id: toastTimer; interval: 2600; onTriggered: toast.opacity = 0 }
    }

    // ------------------------------------------------------------ boot
    function bootstrap() {
        if (App.auth.authenticated)
            Nav.loadMe()
    }
    Connections {
        target: App.auth
        function onAuthenticatedChanged() { window.bootstrap() }
    }
    Component.onCompleted: {
        bootstrap()
        if(Qt.application.arguments.indexOf("--audio-settings") >= 0) audioPanel.open()
    }
    // Aviso quando o DirectX do Windows falhou e o app trocou de renderizador.
    Loader { parent: Overlay.overlay; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; z: 1001
             active: typeof graphicsSafety !== "undefined" && graphicsSafety.noticePending
             source: "qrc:/companion/qml/companion/GraphicsNotice.qml" }
}
