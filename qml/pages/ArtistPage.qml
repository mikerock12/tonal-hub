import QtQuick
import QtQuick.Controls
import "qrc:/companion/qml/companion" as Personal

// Página de artista: banner, populares e discografia.
Flickable {
    id: root

    property bool showListening:false
    property int journalRevision:0
    Connections{target:App.music;function onChanged(){root.journalRevision++}}
    Personal.StatisticsDetail{id:listeningDetail;controller:App.music}
    property var route
    readonly property string artistId: route && route.params ? (route.params.id || "") : ""

    property string name
    property string imageUrl
    property string uri
    property string genres
    property int followers: -1
    property int monthlyListeners: -1
    property int worldRank: 0
    property int popularity: -1
    property var popular: []
    property var releases: []
    property var releaseNext: ({})   // próxima página de cada tipo ("album" | "single" | "compilation")
    property var releaseStatus: ({})
    property var releaseErrors: ({})
    property string releaseFilter: "album"
    property bool showAllPopular: false
    property bool showAllReleases: false
    property bool following: false
    property color tint: "#404040"
    property int serial: 0

    Connections {
        target: App.catalogStats || null
        ignoreUnknownSignals: true
        function onArtistStatsReady(id, stats) {
            if (id !== root.artistId) return
            root.monthlyListeners = stats.monthlyListeners !== undefined && stats.monthlyListeners !== null ? stats.monthlyListeners : -1
            // Spotify only ranks the global top 500 by monthly listeners; 0/absent means unranked.
            root.worldRank = stats.worldRank > 0 ? stats.worldRank : 0
            if (stats.followers !== undefined && stats.followers !== null) root.followers = stats.followers
            const counts = stats.playCounts || ({})
            root.popular = root.popular.map(t => Object.assign({}, t, { playCount: counts[t.uri] !== undefined ? counts[t.uri] : -1 }))
            const order = stats.topTracks || []
            if (order.length > 0) root.popular = root.popular.slice().sort((a, b) => {
                const ai = order.indexOf(a.uri), bi = order.indexOf(b.uri)
                return (ai < 0 ? 999 : ai) - (bi < 0 ? 999 : bi)
            })
        }
    }

    readonly property bool isCurrentContext: uri !== "" && App.player.contextUri === uri

    // O conteúdo começa abaixo do banner (content.y = banner.height): sem somá-lo, o fim da página
    // (a discografia) ficava fora da área de rolagem.
    contentHeight: banner.height + content.implicitHeight + 64
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ThinScrollBar { }

    // callLater: no onRouteChanged o artistId (derivado da rota) ainda é o do artista anterior;
    // adiando, load() roda uma vez só e já com a rota nova.
    onRouteChanged: Qt.callLater(load)

    function load() {
        const s = ++serial
        // Rotas de outro tipo podem chegar aqui durante a troca de página (ver CollectionPage.load).
        if (!route || route.page !== "artist" || artistId === "") return
        contentY = 0
        name = ""; imageUrl = ""; uri = ""; genres = ""; followers = -1; monthlyListeners = -1; worldRank = 0; popularity = -1; popular = []; releases = []; releaseNext = ({}); releaseStatus = ({}); releaseErrors = ({})
        showAllPopular = false; showAllReleases = false; following = false; tint = "#404040"
        releaseFilter = "album"   // o filtro do artista anterior não vale para este

        App.api.call("GET", "/artists/" + artistId, {}, null, function(status, a) {
            if (s !== root.serial || status !== 200) return
            root.name = a.name
            root.uri = a.uri
            root.imageUrl = Theme.bestImage(a.images, 640)
            root.genres = (a.genres || []).slice(0, 3).join(", ")
            root.followers = a.followers && a.followers.total !== undefined ? a.followers.total : -1
            root.popularity = a.popularity !== undefined ? a.popularity : -1
            if (root.imageUrl) App.dominantColor(Theme.bestImage(a.images, 64), function(c) { root.tint = c })
            root.loadPopular(s)
        })

        // Estatísticas públicas são opcionais: sem o componente nativo, a página segue com a Web API.
        if (App.catalogStats) App.catalogStats.artistStats(artistId)

        // Other categories are loaded only when selected; revisits use the API cache.
        loadReleaseGroup("album")

        App.api.call("GET", "/me/library/contains", { uris: "spotify:artist:" + artistId }, null, function(status, data) {
            if (s === root.serial && status === 200 && data && data.length > 0) root.following = data[0]
        })
    }

    function setReleaseState(group, state, error) {
        const states = Object.assign({}, releaseStatus)
        const errors = Object.assign({}, releaseErrors)
        states[group] = state; errors[group] = error || ""
        releaseStatus = states; releaseErrors = errors
    }

    function loadReleaseGroup(group) {
        if (!route || route.page !== "artist" || !artistId || releaseStatus[group] === "loading" || releaseStatus[group] === "ready" || releases.some(r => r.type === group)) return
        const s = serial
        setReleaseState(group, "loading", "")
        App.api.call("GET", "/artists/" + artistId + "/albums", {include_groups: group, limit: 10}, null, function(status, data) {
            if (s !== root.serial) return
            if (status === 200 && data && Array.isArray(data.items)) {
                root.addReleases(group, data)
                root.setReleaseState(group, "ready", "")
            } else {
                root.setReleaseState(group, "error", data && data.error && data.error.message ? data.error.message : qsTr("Não foi possível carregar os lançamentos (HTTP %1).").arg(status))
            }
        })
    }

    function addReleases(group, page) {
        root.releases = root.releases.concat(page.items.filter(al => al && !root.releases.some(r => r.id === al.id && r.type === group)).slice(0, Math.max(0, 50 - root.releases.filter(r => r.type === group).length)).map(function(al) {
            return { kind: "album", id: al.id, uri: al.uri, title: al.name, type: group,
                     subtitle: (al.release_date || "").substring(0, 4) + " • " +
                               (al.album_type === "single" ? qsTr("Single") : al.album_type === "compilation" ? qsTr("Compilação") : qsTr("Álbum")),
                     imageUrl: Theme.bestImage(al.images, 300) }
        }))
        const next = Object.assign({}, root.releaseNext)
        next[group] = page.next || ""
        root.releaseNext = next
    }

    // "Mostrar tudo": busca o resto do tipo escolhido, uma página (10) por vez, até 50 lançamentos.
    // Só sob demanda, para não gastar a cota da API em toda visita.
    function loadMoreReleases() {
        const group = releaseFilter
        const url = releaseNext[group]
        if (!url || releaseStatus[group] === "loading" || releases.filter(r => r.type === group).length >= 50) return
        setReleaseState(group, "loading", "")
        const s = serial
        const n = Object.assign({}, releaseNext)
        n[group] = ""   // evita pedir a mesma página duas vezes
        releaseNext = n
        App.api.call("GET", url, {}, null, function(status, data) {
            if (s !== root.serial) return
            if (status !== 200) {   // devolve o link para dar para tentar de novo
                const back = Object.assign({}, root.releaseNext)
                back[group] = url
                root.releaseNext = back
                root.setReleaseState(group, "error", data && data.error ? data.error.message : qsTr("Falha ao carregar mais lançamentos."))
                return
            }
            root.addReleases(group, data)
            root.setReleaseState(group, "ready", "")
        })
    }

    onReleaseFilterChanged: { showAllReleases = false; loadReleaseGroup(releaseFilter) }

    // O endpoint de "top tracks" saiu do modo de desenvolvimento em fev/2026.
    // A busca por artist:"Nome" devolve as faixas mais relevantes do artista, o que dá um resultado parecido.
    function loadPopular(s) {
        App.api.call("GET", "/search", { q: "artist:\"" + name + "\"", type: "track", limit: 10 }, null, function(status, data) {
            if (s !== root.serial || status !== 200) return
            root.popular = data.tracks.items
                .filter(t => t && t.artists.some(a => a.id === root.artistId))
                .map(t => ({ uri: t.uri, name: t.name, artists: t.artists, artistsText: Theme.joinNames(t.artists),
                             album: t.album.name, albumId: t.album.id, coverUrl: Theme.bestImage(t.album.images, 64),
                             durationMs: t.duration_ms, explicit: t.explicit, popularity: t.popularity !== undefined ? t.popularity : -1 }))
        })
    }

    function toggleFollow() {
        const newState = !following
        following = newState
        App.api.call(newState ? "PUT" : "DELETE", "/me/library", { uris: uri }, null, function(status) {
            if (status >= 300) { root.following = !newState; Nav.toast(qsTr("Não consegui atualizar")) }
            else Nav.toast(newState ? qsTr("Você agora segue %1 no Spotify").arg(root.name) : qsTr("Você deixou de seguir %1 no Spotify").arg(root.name))
        })
    }

    function playArtist() {
        if (isCurrentContext) App.player.togglePlay()
        else App.player.playContext(uri)
    }

    // ------------------------------------------------------------ banner
    Item {
        id: banner
        width: root.width
        height: 360

        Rectangle { anchors.fill: parent; color: root.tint }
        Cover {
            anchors.fill: parent
            source: root.imageUrl
            radius: 0
            placeholderIcon: Icons.personS
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.3; color: "transparent" }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.6) }
            }
        }
        Column {
            x: 24
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            width: parent.width - 48
            spacing: 4
            Label {
                text: root.genres !== "" ? root.genres : qsTr("Artista")
                color: Theme.textPrimary
                font.pixelSize: 14
            }
            Label {
                visible: root.followers >= 0 || root.monthlyListeners >= 0 || root.worldRank > 0 || root.popularity >= 0
                width: parent.width
                text: [
                    root.followers >= 0 ? root.followers.toLocaleString() + qsTr(" seguidores") : "",
                    root.monthlyListeners >= 0 ? root.monthlyListeners.toLocaleString() + qsTr(" ouvintes mensais") : "",
                    root.worldRank > 0 ? "#" + root.worldRank + qsTr(" no mundo em ouvintes mensais") : "",
                    root.popularity >= 0 ? qsTr("Popularidade %1/100").arg(root.popularity) : ""
                ].filter(p => p !== "").join(" • ")
                color: Theme.textPrimary
                font.pixelSize: 14
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                text: root.name
                color: Theme.textPrimary
                font.pixelSize: root.name.length < 16 && root.width > 800 ? 88 : 56
                font.weight: Font.Black
                font.letterSpacing: -1.5
                elide: Text.ElideRight
            }
        }
    }

    // ------------------------------------------------------------ conteúdo
    Rectangle {
        y: banner.height
        width: root.width
        height: 300
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.darker(root.tint, 2.4) }
            GradientStop { position: 1; color: Theme.panel }
        }
    }

    Column {
        id: content
        y: banner.height
        x: 24
        width: root.width - 48
        spacing: 24
        topPadding: 24

        Row {
            spacing: 24
            PlayButton {
                anchors.verticalCenter: parent.verticalCenter
                diameter: 56
                playing: root.isCurrentContext && App.player.isPlaying
                onClicked: root.playArtist()
            }
            // Seguir: pílula cheia na cor de destaque; Seguindo: contorno com ✓ na mesma cor.
            Rectangle {
                id: followButton
                anchors.verticalCenter: parent.verticalCenter
                width: followLabel.implicitWidth + 40
                height: 36
                radius: 18
                color: root.following ? "transparent" : (followMouse.containsMouse ? Theme.accentHover : Theme.accent)
                border.width: 2
                border.color: root.following ? Theme.accent : "transparent"
                scale: followMouse.pressed ? 0.94 : followMouse.containsMouse ? 1.04 : 1
                Behavior on color { ColorAnimation { duration: 180 } }
                Behavior on scale { NumberAnimation { duration: 120 } }
                Accessible.role: Accessible.Button
                Accessible.name: root.following ? qsTr("Seguindo. Clique para deixar de seguir") : qsTr("Seguir artista no Spotify")
                Label {
                    id: followLabel
                    anchors.centerIn: parent
                    text: root.following ? qsTr("✓  Seguindo") : qsTr("+  Seguir")
                    color: root.following ? Theme.accent : Theme.textOnAccent
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    Behavior on color { ColorAnimation { duration: 180 } }
                }
                MouseArea {
                    id: followMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleFollow()
                }
            }
        }

        Row{spacing:12;Button{text:root.showListening?"Ocultar estatísticas":"Estatísticas";onClicked:root.showListening=!root.showListening}Button{visible:root.showListening;text:{root.journalRevision;const s=App.music.summary("artist",root.name);return(s.plays||0)+" escutas · "+((s.ms||0)/60000).toFixed(1)+" min · "+(s.tracks||0)+" músicas"}onClicked:{listeningDetail.report=App.music.statistics(180,"artists").rows.find(r=>r.label===root.name)||{};listeningDetail.open()}}}
        // Populares
        Column {
            visible: root.popular.length > 0
            width: parent.width
            spacing: 8
            SectionHeader { width: parent.width; title: qsTr("Populares") }
            Repeater {
                model: root.showAllPopular ? root.popular : root.popular.slice(0, 5)
                TrackRow {
                    id: prow
                    required property var modelData
                    required property int index
                    width: parent.width
                    number: index + 1
                    showStats:root.showListening
                    listening:{root.journalRevision;return App.music.summary("track","Spotify|||"+modelData.uri)}
                    title: modelData.name
                    artists: modelData.artistsText
                    album: modelData.album
                    coverUrl: modelData.coverUrl
                    durationMs: modelData.durationMs
                    catalogStats: modelData.playCount >= 0 ? App.catalogStats.compact(modelData.playCount) + qsTr(" plays") : (modelData.popularity >= 0 ? qsTr("Popularidade %1/100").arg(modelData.popularity) : "")
                    explicitContent: !!modelData.explicit
                    showAlbum: false
                    isCurrent: App.player.trackUri === modelData.uri
                    isPlaying: App.player.isPlaying
                    onPlay: App.player.playUris(root.popular.map(t => t.uri), index)
                    onArtistClicked: if (modelData.artists[0].id !== root.artistId) Nav.go("artist", { id: modelData.artists[0].id })
                    onAlbumClicked: Nav.go("album", { id: modelData.albumId })
                    onMenuRequested: (mx, my) => Nav.trackMenuRequested(
                        modelData, prow, mx, my)
                }
            }
            Label {
                visible: root.popular.length > 5
                leftPadding: 16
                topPadding: 8
                text: root.showAllPopular ? qsTr("Mostrar menos") : qsTr("Ver mais")
                color: Theme.textSecondary
                font.pixelSize: 14
                font.weight: Font.Bold
                font.underline: moreMouse.containsMouse
                MouseArea {
                    id: moreMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.showAllPopular = !root.showAllPopular
                }
            }
        }

        // Discografia
        Column {
            objectName: "artistDiscography"
            width: parent.width
            spacing: 12
            SectionHeader { width: parent.width; title: qsTr("Discografia") }
            Row {
                spacing: 8
                Chip { text: qsTr("Álbuns"); checked: root.releaseFilter === "album"; onClicked: root.releaseFilter = "album" }
                Chip { text: qsTr("Singles e EPs"); checked: root.releaseFilter === "single"; onClicked: root.releaseFilter = "single" }
                Chip {
                    text: qsTr("Coletâneas"); checked: root.releaseFilter === "compilation"; onClicked: root.releaseFilter = "compilation"
                }
            }
            Label {
                objectName: "discographyStatus"
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.textSecondary
                visible: text !== ""
                text: root.releaseStatus[root.releaseFilter] === "loading" ? qsTr("Carregando lançamentos…") :
                      root.releaseStatus[root.releaseFilter] === "error" ? root.releaseErrors[root.releaseFilter] :
                      root.releaseStatus[root.releaseFilter] === "ready" && !root.releases.some(r => r.type === root.releaseFilter) ? qsTr("Nenhum lançamento nesta categoria.") : ""
            }
            Button {
                objectName: "discographyRetry"
                visible: root.releaseStatus[root.releaseFilter] === "error"
                text: qsTr("Tentar novamente")
                onClicked: { if (root.releaseNext[root.releaseFilter]) root.loadMoreReleases(); else root.loadReleaseGroup(root.releaseFilter) }
            }
            HorizontalShelf {
                visible: model.length > 0
                width: parent.width
                title: ""
                showAll: root.showAllReleases
                model: root.releases.filter(r => r.type === root.releaseFilter)
                onShowAllClicked: { root.showAllReleases = true; root.loadMoreReleases() }
                onItemClicked: (c) => Nav.go("album", { id: c.id })
                onItemPlayClicked: (c) => App.player.playContext(c.uri)
                // 0.20.0: álbuns do artista na fila (botão ao passar o mouse ou clique direito).
                queueable: true
                onItemQueueClicked: (c) => Playlists.enqueueCollection("album", c.id, c.title)
                onItemContextRequested: (c) => { releaseMenu.release = c; releaseMenu.popup() }
            }
            Button {
                visible: !!root.releaseNext[root.releaseFilter] && root.releaseStatus[root.releaseFilter] === "ready" && root.releases.filter(r => r.type === root.releaseFilter).length < 50
                text: qsTr("Carregar mais")
                onClicked: { root.showAllReleases = true; root.loadMoreReleases() }
            }
        }
    }

    DarkMenu {
        id: releaseMenu
        objectName: "releaseMenu"
        property var release: ({})
        DarkMenuItem { text: qsTr("Tocar"); onTriggered: App.player.playContext(releaseMenu.release.uri) }
        DarkMenuItem { objectName: "releaseEnqueue"; text: qsTr("Adicionar álbum à fila"); onTriggered: Playlists.enqueueCollection("album", releaseMenu.release.id, releaseMenu.release.title) }
        DarkMenuItem { text: qsTr("Abrir álbum"); onTriggered: Nav.go("album", { id: releaseMenu.release.id }) }
    }
}
