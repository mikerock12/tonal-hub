import QtQuick
import QtQuick.Controls
import "qrc:/companion/qml/companion" as Personal

// Página de Playlist, Álbum ou Músicas Curtidas.
Item {
    id: root

    property bool listShaken:false
    // Campo "public" conferido no Spotify (playlists suas): true no perfil, false fora do perfil.
    property bool isPublic:false
    property bool randomPlayback:false
    property bool discoveryPlayback:false
    property bool mixTouched:false
    property bool loadingMix:false
    property var pendingMix:null
    // 0.22.0: ordenar vê a coleção inteira, não só as páginas já exibidas. Antes de ordenar, todas as
    // páginas são carregadas (até fullLoadMax faixas, com progresso); tocar/enfileirar continua no
    // limite da fila (500).
    property bool loadingAll:false
    property var pendingAll:null
    readonly property int fullLoadMax:10000
    property var originalOrder:[]
    property var sourceRows:[]
    property string sortMode:"original"
    property bool sortDescending:false
    property var sortModes:[
        {id:"original",label:qsTr("Ordem original")},{id:"position",label:qsTr("Posição 1 → fim")},{id:"title",label:qsTr("Título A–Z")},
        {id:"duration",label:qsTr("Duração")},{id:"artist",label:qsTr("Artista A–Z")},
        {id:"album",label:qsTr("Álbum A–Z")},{id:"genre",label:qsTr("Gênero A–Z")},
        {id:"plays",label:qsTr("Mais tocadas (Spotify)")},{id:"albumFavorites",label:qsTr("Favoritos do álbum")},
        {id:"followers",label:qsTr("Seguidores do artista")}
    ]
    property int mixSeed:Math.floor(Math.random()*2147483647)
    property var waitingAlbums:[]
    property bool waitingPlays:false
    property string sortStatus:""
    function sortLabel(mode,descending){const m=sortModes.find(x=>x.id===mode);if(!m||mode==="original")return qsTr("Ordem original");if(mode==="position")return descending?qsTr("Posição fim → 1"):qsTr("Posição 1 → fim");const text=["title","artist","album","genre"].indexOf(mode)>=0;return m.label.replace(" A–Z","")+(text?(descending?" Z–A":" A–Z"):(descending?" ↓":" ↑"))}
    function playsOf(row){return row.playCount>=0?row.playCount:(App.catalogStats?App.catalogStats.plays(row.uri):-1)}
    function albumIds(){if(root.kind==="album")return[routeId()];return[...new Set(sourceRows.map(r=>r.albumId).filter(id=>id))]}
    function routeId(){return route&&route.params?(route.params.id||""):""}
    function requestPlays(){if(App.catalogStats&&sourceRows.length)App.catalogStats.requestAlbums(albumIds())}
    function checkPlays(){if(!waitingPlays||!App.catalogStats)return;let known=0;for(const id of waitingAlbums)if(App.catalogStats.albumKnown(id))known++;if(known>=waitingAlbums.length||App.catalogStats.pendingAlbums()===0){waitingPlays=false;sortStatus="";rebuildSorted();afterSort()}else sortStatus=qsTr("Carregando plays do Spotify: %1/%2 álbuns…").arg(known).arg(waitingAlbums.length)}
    // Ordenar a coleção que está tocando também reordena as próximas da fila atual.
    function afterSort(){if(sortMode!=="original"&&playingHere())applyToPlaying()}
    Connections{target:App.catalogStats||null;ignoreUnknownSignals:true;function onPlaysChanged(){root.checkPlays()}}
    function rawRows(){let rows=[];for(let i=0;i<trackModel.count;i++)rows.push(JSON.parse(JSON.stringify(trackModel.get(i))));return rows}
    function mixRows(){return rawRows().map(t=>({provider:"Spotify",id:t.uri,uri:t.uri,title:t.name,artist:t.artistsText,artistId:t.artistId,album:t.album,albumId:t.albumId,image:t.coverUrl,durationMs:t.durationMs,year:t.releaseYear||parseInt(root.year)||0}))}
    function personalRow(index){const t=trackModel.get(index);if(!t)return{};return{provider:"Spotify",id:t.uri,uri:t.uri,title:t.name,artist:t.artistsText,artistId:t.artistId,album:t.album,albumId:t.albumId,image:t.coverUrl,durationMs:t.durationMs,year:t.releaseYear||parseInt(root.year)||0}}
    function compareRows(a,b,mode) {
        if (mode==="position") return root.sortDescending?b.originalIndex-a.originalIndex:a.originalIndex-b.originalIndex
        const textKeys={title:"name",artist:"artistsText",album:"album",genre:"genre"}
        if (textKeys[mode]) {
            const av=(a[textKeys[mode]]||"").trim(),bv=(b[textKeys[mode]]||"").trim()
            if (!av && bv) return 1
            if (av && !bv) return -1
            const text=av.localeCompare(bv,"pt-BR",{sensitivity:"base"})
            return (root.sortDescending?-text:text) || a.originalIndex-b.originalIndex
        }
        const keys={duration:"durationMs",plays:"sortPlayCount",albumFavorites:"albumFavoriteCount",followers:"artistFollowers"}
        const av=a[keys[mode]]===undefined?-1:a[keys[mode]],bv=b[keys[mode]]===undefined?-1:b[keys[mode]]
        if (av<0 && bv>=0) return 1
        if (bv<0 && av>=0) return -1
        const direction=root.sortDescending?-1:1
        return (av-bv)*direction || a.originalIndex-b.originalIndex
    }
    function rebuildSorted() {
        let rows=sourceRows.map((t,i)=>Object.assign({},t,{originalIndex:i,sortPlayCount:root.playsOf(t)}))
        if (sortMode!=="original") rows.sort((a,b)=>compareRows(a,b,sortMode))
        trackModel.clear();for (let row of rows) trackModel.append(row)
    }
    function chooseSort(mode) {
        ensureAll(function() {
            if (sortMode===mode && mode!=="original") sortDescending=!sortDescending
            else { sortMode=mode; sortDescending=["plays","albumFavorites","followers"].indexOf(mode)>=0 }
            listShaken=false;originalOrder=[];mixTouched=mode!=="original"||randomPlayback||discoveryPlayback
            if (mode==="genre"||mode==="followers") { loadArtistMetadata(0,[]); return }
            if (mode==="albumFavorites") Nav.toast(qsTr("O Spotify não informa o total de favoritos dos álbuns; itens sem dado ficam no fim."))
            if (mode==="plays"&&App.catalogStats) { waitingAlbums=albumIds();waitingPlays=true;App.catalogStats.requestAlbums(waitingAlbums);checkPlays();return }
            rebuildSorted();afterSort()
        })
    }
    function loadArtistMetadata(offset,ids) {
        if (offset===0) {
            const wanted={}
            for (let row of sourceRows) if (row.artistId && !row.artistMetadata) wanted[row.artistId]=true
            ids=Object.keys(wanted)
            if (!ids.length) { rebuildSorted(); return }
        }
        const s=serial,chunk=ids.slice(offset,offset+50)
        App.api.call("GET","/artists",{ids:chunk.join(",")},null,function(status,data) {
            if (s!==root.serial) return
            if (status!==200) { Nav.toast(qsTr("Não foi possível carregar gêneros/seguidores. A ordenação usará os dados disponíveis."));rebuildSorted();return }
            const details={};for (let artist of data.artists||[]) details[artist.id]=artist
            sourceRows=sourceRows.map(row=>{
                const a=details[row.artistId];if(!a)return row
                return Object.assign({},row,{artistMetadata:true,genre:(a.genres||[]).join(", "),artistFollowers:a.followers&&a.followers.total!==undefined?a.followers.total:-1})
            })
            if (offset+50<ids.length) loadArtistMetadata(offset+50,ids);else {rebuildSorted();afterSort()}
        })
    }
    function likedAt(index){const t=personalRow(index);return!!t.uri&&App.music.liked(t)}
    function favoriteAt(index){const t=personalRow(index);if(t.uri)App.music.favorite(t)}
    function fullLoadText(){const whole=totalTracks>0?Math.min(totalTracks,fullLoadMax):0;return whole>0?qsTr("Carregando a seleção inteira: %1 de %2 músicas (%3%)…").arg(trackModel.count).arg(whole).arg(Math.min(100,Math.floor(trackModel.count*100/whole))):qsTr("Carregando a seleção inteira: %1 músicas…").arg(trackModel.count)}
    function ensureAll(action){if(loadError!==""){Nav.toast(loadError);return}if(loadingAll){const before=pendingAll;pendingAll=function(){if(before)before();action()};return}if(loading||loadingMix){Nav.toast(qsTr("Aguarde o carregamento da seleção."));return}if(nextUrl!==""&&trackModel.count<fullLoadMax){pendingAll=action;loadingAll=true;sortStatus=fullLoadText();loadMore()}else action()}
    function finishLoadAll(){loadingAll=false;const action=pendingAll;pendingAll=null;sortStatus="";if(nextUrl!=="")Nav.toast(qsTr("Ordenação limitada às primeiras %1 músicas.").arg(fullLoadMax));if(action)action()}
    function ensureMix(action){if(loadError!==""){Nav.toast(loadError);return}if(loading||loadingMix||loadingAll){Nav.toast("Aguarde o carregamento da seleção.");return}if(nextUrl!==""&&trackModel.count<500){pendingMix=action;loadingMix=true;loadMore()}else action()}
    // Quando esta coleção é a que toca, os modos valem na hora para a fila
    // atual, a partir da música que toca; senão, valem no próximo Reproduzir.
    function playingHere(){const u=App.player.trackUri||"";if(!App.player.hasTrack||App.player.localPlayback||!u.startsWith("spotify:track:"))return false;for(let i=0;i<trackModel.count;i++)if(trackModel.get(i).uri===u)return true;return false}
    function applyToPlaying(){if(!playingHere())return false;ensureAll(function(){const rows=root.mixRows();const i=rows.findIndex(r=>r.uri===App.player.trackUri);if(i<0)return;const rest=root.sortMode!=="original"&&!root.randomPlayback?rows.filter((r,k)=>k!==i):(root.randomPlayback||root.listShaken)?rows.slice(i+1).concat(rows.slice(0,i)):rows.slice(i+1);if(!rest.length){Nav.toast("Não há próximas músicas nesta seleção.");return}App.listeningMix.applyModes([rows[i]].concat(rest),false,root.randomPlayback,root.discoveryPlayback);root.mixTouched=false;Nav.toast(root.discoveryPlayback?"Preparando a Descoberta 2+1 na fila atual…":"Fila atual atualizada; a música continua.")});return true}
    function restoreOrder(){if(!listShaken)return;App.listeningMix.cancel();trackModel.clear();for(let t of originalOrder)trackModel.append(t);listShaken=false;sortMode="original";sortDescending=false;mixTouched=true;applyToPlaying()}
    function shakeList(){App.listeningMix.cancel();ensureAll(function(){sortMode="original";sortDescending=false;if(!root.listShaken)root.originalOrder=root.rawRows();let before=JSON.stringify(root.rawRows().map(t=>t.uri));let order=[];for(let attempt=0;attempt<5;attempt++){root.mixSeed=Math.floor(Math.random()*2147483647);order=App.listeningMix.order(root.originalOrder.length,root.mixSeed);if(JSON.stringify(order.map(i=>root.originalOrder[i].uri))!==before)break}trackModel.clear();for(let i of order)trackModel.append(root.originalOrder[i]);root.listShaken=true;root.mixTouched=true;root.applyToPlaying()})}
    Connections{target:App.player;function onPlaybackRequested(){root.pendingMix=null;root.loadingMix=false}}
    property bool showListening:false
    property int journalRevision:0
    Connections{target:App.music;function onChanged(){root.journalRevision++}}
    Personal.StatisticsDetail{id:listeningDetail;controller:App.music}
    property var route
    readonly property string kind: route ? route.page : ""          // playlist | album | liked
    readonly property string itemId: route && route.params ? (route.params.id || "") : ""

    // metadados do cabeçalho
    property string typeLabel
    property string title
    property string description
    property string imageUrl
    property string uri
    property string ownerName
    property string ownerId
    property string artistId
    property string year
    property string releaseDate
    property string copyright
    property int totalTracks: -1
    property int popularity: -1
    property int followerCount: -1
    property real totalDurationMs: 0
    property bool contentsAvailable: true
    property bool owned: false          // aceita músicas: sua ou colaborativa
    property bool isOwner: false        // só o dono muda nome e descrição e exclui
    property string snapshotId: ""

    // Arraste de faixa (playlist sua): a linha muda de lugar no modelo enquanto anda, e só ao soltar vai
    // um PUT com a posição final. Mover no modelo mantém a linha arrastada na tela: a lista recicla as linhas
    // que saem dela (reuseItems) e a linha perderia o mouse.
    property int dragFrom: -1        // posição original
    property int dragIndex: -1       // posição atual
    property real dragY: 0           // ponteiro, em coordenadas da lista
    property bool saved: false
    property bool loading: false
    property string loadError: ""
    property string nextUrl: ""
    property color tint: "#535353"
    property int serial: 0

    readonly property string playUri: kind === "liked" ? Nav.likedSongsUri() : uri
    readonly property bool isCurrentContext: playUri !== "" && App.player.contextUri === playUri

    // callLater: no onRouteChanged os bindings derivados (kind, itemId) ainda têm o valor da rota
    // anterior; adiando, load() roda uma vez só e já com a rota nova.
    onRouteChanged: Qt.callLater(load)

    ListModel { id: trackModel }

    // ------------------------------------------------------------ dados
    function reset() {
        serial++
        listShaken=false;randomPlayback=false;discoveryPlayback=false;mixTouched=false;loadingMix=false;pendingMix=null;loadingAll=false;pendingAll=null;originalOrder=[];sourceRows=[];sortMode="original";sortDescending=false;waitingPlays=false;sortStatus=""
        trackModel.clear()
        // Depois de clear() + append() o ListView põe currentIndex em 0 sozinho, e a primeira
        // faixa aparecia selecionada sem ninguém clicar nela.
        list.currentIndex = -1
        typeLabel = ""; title = ""; description = ""; imageUrl = ""; uri = ""
        ownerName = ""; ownerId = ""; artistId = ""; year = ""; releaseDate = ""; copyright = ""
        totalTracks = -1; popularity = -1; followerCount = -1; totalDurationMs = 0; contentsAvailable = true; owned = false; saved = false
        isOwner = false; snapshotId = ""
        nextUrl = ""; tint = "#535353"
        loadError = ""
        list.positionViewAtBeginning()
    }

    function failLoad(status, data) {
        loading = false; loadingMix = false; pendingMix = null
        if (loadingAll) { loadingAll = false; pendingAll = null; sortStatus = qsTr("A ordenação precisa da seleção inteira; o carregamento parou. Tente de novo.") }
        if (status === 429)
            loadError = data && data.error && data.error.message ? data.error.message : qsTr("O Spotify limitou esta consulta. Aguarde e tente novamente.")
        else if (status === 401) loadError = qsTr("A sessão Spotify expirou. Entre novamente em Conta.")
        else if (status === 403) loadError = qsTr("O Spotify não permitiu acessar esta seleção (HTTP 403).")
        else if (status === 404) loadError = qsTr("Esta seleção não foi encontrada ou não está acessível para sua conta (HTTP 404).")
        else loadError = status === 0 ? qsTr("Não foi possível conectar ao Spotify. Verifique a conexão e tente novamente.") : qsTr("Não foi possível carregar esta seleção (HTTP %1). Tente novamente.").arg(status)
    }

    function retryFailed() {
        if (loading) return
        if (trackModel.count > 0 && nextUrl !== "") { loadError = ""; loadMore() }
        else load()
    }

    function load() {
        // Durante a troca de página o Binding do Main.qml pode entregar a rota nova a esta página
        // que está saindo (ex.: playlist → artista). Rotas de outro tipo são ignoradas.
        if (!route || ["playlist", "album", "liked"].indexOf(route.page) < 0) return
        reset()
        const s = serial
        loading = true

        if (kind === "liked") {
            typeLabel = qsTr("Playlist")
            title = qsTr("Músicas Curtidas")
            tint = Theme.accent
            ownerName = Nav.me ? (Nav.me.display_name || Nav.me.id) : ""
            fetchPage("/me/tracks?limit=50", s)
            return
        }
        if (itemId === "") { failLoad(404, null); return }

        if (kind === "album") {
            App.api.call("GET", "/albums/" + itemId, {}, null, function(status, a) {
                if (s !== root.serial) return
                root.loading = false
                if (status !== 200) { root.failLoad(status, a); return }
                root.typeLabel = a.album_type === "single" ? qsTr("Single") : a.album_type === "compilation" ? qsTr("Compilação") : qsTr("Álbum")
                root.title = a.name
                root.uri = a.uri
                root.imageUrl = Theme.bestImage(a.images, 300)
                root.ownerName = Theme.joinNames(a.artists)
                root.artistId = a.artists.length > 0 ? a.artists[0].id : ""
                root.year = (a.release_date || "").substring(0, 4)
                root.releaseDate = a.release_date || ""
                root.totalTracks = a.total_tracks
                root.popularity = a.popularity !== undefined ? a.popularity : -1
                root.copyright = a.copyrights && a.copyrights.length > 0 ? a.copyrights.map(c => (c.type === "P" ? "℗ " : "© ") + c.text.replace(/^[©℗]\s*/, "")).join("\n") : ""
                root.appendTracks(a.tracks.items, a)
                root.nextUrl = a.tracks.next || ""
                root.updateTint()
                root.checkSaved()
            })
            return
        }

        // playlist
        App.api.call("GET", "/playlists/" + itemId, {}, null, function(status, p) {
            if (s !== root.serial) return
            root.loading = false
            if (status !== 200) { root.failLoad(status, p); return }
            // "public" é palavra reservada no modo estrito: o parser do QML não aceita p.public
            root.typeLabel = p["public"] === false ? qsTr("Playlist fora do perfil") : qsTr("Playlist")
            root.isPublic = p["public"] === true
            root.title = p.name
            root.uri = p.uri
            root.description = App.cleanPlaylistDetails("", p.description || "").display
            root.imageUrl = Theme.bestImage(p.images, 300)
            root.ownerName = p.owner ? (p.owner.display_name || p.owner.id) : ""
            root.ownerId = p.owner ? p.owner.id : ""
            root.isOwner = !!(Nav.me && p.owner && p.owner.id === Nav.me.id)
            root.owned = root.isOwner || !!p.collaborative
            root.snapshotId = p.snapshot_id || ""
            root.followerCount = p.followers && p.followers.total !== undefined ? p.followers.total : -1
            // Fev/2026: o conteúdo vem em "items" (antes "tracks") e só para playlists suas/colaborativas.
            const page = p.items || p.tracks
            if (page && page.items) {
                root.totalTracks = page.total
                root.appendPlaylistEntries(page.items)
                root.nextUrl = page.next || ""
            } else {
                root.contentsAvailable = false
                if (page && page.total !== undefined) root.totalTracks = page.total
            }
            root.updateTint()
            root.checkSaved()
        })
    }

    function fetchPage(url, s) {
        loading = true
        loadError = ""
        App.api.call("GET", url, {}, null, function(status, data) {
            if (s !== root.serial) return
            root.loading = false
            if (status !== 200) { root.failLoad(status, data); return }
            if (root.kind === "album") {
                root.appendTracks(data.items, null)
            } else {
                if (root.totalTracks < 0 || root.kind === "liked") root.totalTracks = data.total
                root.appendPlaylistEntries(data.items)
            }
            root.nextUrl = data.next || ""
            if(root.loadingAll){if(root.nextUrl!==""&&trackModel.count<root.fullLoadMax){root.sortStatus=root.fullLoadText();root.loadMore()}else root.finishLoadAll()}
            if(root.loadingMix){if(root.nextUrl!==""&&trackModel.count<500)root.loadMore();else{root.loadingMix=false;let action=root.pendingMix;root.pendingMix=null;if(root.nextUrl!=="")Nav.toast("Mix limitado às primeiras 500 músicas carregadas.");if(action)action()}}
        })
    }

    function loadMore() {
        if (loading || loadError !== "" || nextUrl === "") return
        fetchPage(nextUrl, serial)
    }

    // Entradas de playlist / curtidas: { added_at, item|track }
    function appendPlaylistEntries(entries) {
        const rows = []
        for (let i = 0; i < entries.length; ++i) {
            const e = entries[i]
            const t = e.item || e.track
            if (!t || !t.uri) continue
            rows.push(makeRow(t, t.album, e.added_at || ""))
        }
        addRows(rows)
    }

    // Faixas de álbum (sem objeto album embutido)
    function appendTracks(items, album) {
        const rows = []
        for (let i = 0; i < items.length; ++i)
            rows.push(makeRow(items[i], items[i].album || album, ""))
        addRows(rows)
    }

    function makeRow(t, album, addedAt) {
        const artists = t.artists || (t.show ? [{ name: t.show.name, id: "" }] : [])
        const row = {
            uri: t.uri,
            name: t.name || "",
            artistsText: Theme.joinNames(artists),
            artistId: artists.length > 0 && artists[0].id ? artists[0].id : "",
            artistsJson: JSON.stringify(artists.map(a => ({ id: a.id || "", name: a.name }))),
            album: album ? album.name : "",
            albumId: album ? album.id : "",
            releaseYear: album ? (parseInt(album.release_date)||0) : 0,
            coverUrl: album && album.images ? Theme.bestImage(album.images, 64) : "",
            durationMs: t.duration_ms || 0,
            addedAt: addedAt,
            explicit: !!t.explicit,
            popularity: t.popularity !== undefined ? t.popularity : -1,
            playCount: t.playcount !== undefined ? Number(t.playcount) : (t.playCount !== undefined ? t.playCount : -1),
            localPlays: App.music.summary("track","Spotify|||"+t.uri).plays || 0,
            albumFavoriteCount: t.albumFavoriteCount !== undefined ? t.albumFavoriteCount : -1,
            artistFollowers: -1,
            genre: t.genre || "",
            artistMetadata: false
        }
        return row
    }
    // Uma página por vez: uma cópia de sourceRows e, se ordenado, uma reordenação por página.
    function addRows(rows) {
        if (!rows.length) return
        sourceRows = sourceRows.concat(rows)
        if (sortMode !== "original" && !loadingAll) rebuildSorted(); else for (const row of rows) trackModel.append(row)
        Qt.callLater(requestPlays)
        for (const row of rows) totalDurationMs += row.durationMs
    }

    function updateTint() {
        if (imageUrl !== "")
            App.dominantColor(imageUrl, function(c) { root.tint = c })
    }

    function checkSaved() {
        if (uri === "") return
        App.api.call("GET", "/me/library/contains", { uris: uri }, null, function(status, data) {
            if (status === 200 && data && data.length > 0) root.saved = data[0]
        })
    }

    function toggleSaved() {
        const newState = !saved
        saved = newState
        App.api.call(newState ? "PUT" : "DELETE", "/me/library", { uris: uri }, null, function(status) {
            if (status >= 300) { root.saved = !newState; Nav.toast(qsTr("Não consegui atualizar Sua Biblioteca")) }
            else Nav.toast(newState ? qsTr("Salvo em Sua Biblioteca") : qsTr("Removido de Sua Biblioteca"))
        })
    }

    // ------------------------------------------------------------ edição (playlists suas)
    function saveDetails(name, description) {
        const id = itemId
        const clean = App.cleanPlaylistDetails(name, description)
        if (clean.name === "") { Nav.toast(qsTr("O nome da playlist não pode ficar vazio.")); return }
        const fields = {}
        if (clean.name !== root.title) fields.name = clean.name
        if (clean.description !== App.cleanPlaylistDetails("", root.description).description) fields.description = clean.description
        if (Object.keys(fields).length === 0) { Nav.toast(qsTr("Nada mudou na playlist.")); return }
        Playlists.update(id, fields, function(done, saved) {
            if (!done || id !== root.itemId) return
            if (saved.name !== undefined) root.title = saved.name
            if (saved.description !== undefined) root.description = saved.description
            if (saved.description !== undefined || fields.description === undefined) Nav.toast(qsTr("Playlist atualizada no Spotify."))
        })
    }

    function deletePlaylist() {
        Playlists.remove(uri, function(done) {
            if (!done) return
            if (Nav.canBack) Nav.back()
            else Nav.go("home")
        })
    }

    // A API tira todas as ocorrências da faixa; a lista faz o mesmo, sem recarregar a página.
    function removeTrack(trackUri) {
        const id = itemId
        Playlists.removeTrack(id, trackUri, snapshotId, function(done, snapshot) {
            if (!done || id !== root.itemId) return
            if (snapshot) root.snapshotId = snapshot
            let removed = 0
            for (let i = trackModel.count - 1; i >= 0; --i) {
                const row = trackModel.get(i)
                if (row.uri !== trackUri) continue
                root.totalDurationMs -= row.durationMs
                trackModel.remove(i)
                ++removed
            }
            if (root.totalTracks >= removed) root.totalTracks -= removed
            list.currentIndex = -1
        })
    }

    function dragStart(index) {
        dragFrom = index
        dragIndex = index
        list.currentIndex = -1
    }

    function dragMove(sceneX, sceneY) {
        dragY = list.mapFromItem(null, sceneX, sceneY).y
        updateDragTarget()
    }

    function updateDragTarget() {
        if (dragIndex < 0) return
        const y = list.contentY + dragY
        let target = list.indexAt(list.width / 2, y)
        if (target < 0) {
            // Fora das linhas: abaixo da última (rodapé) ou acima da primeira (cabeçalho).
            const last = list.itemAtIndex(trackModel.count - 1)
            target = last && y > last.y ? trackModel.count - 1 : 0
        }
        if (target === dragIndex) return
        trackModel.move(dragIndex, target, 1)
        dragIndex = target
    }

    function dragEnd(canceled) {
        const from = dragFrom
        const to = dragIndex
        dragFrom = -1
        dragIndex = -1
        if (from < 0 || to === from) return
        if (canceled) {
            trackModel.move(to, from, 1)
            return
        }
        const id = itemId
        // insert_before conta as posições de antes da mudança: descendo, é a posição seguinte à de destino.
        Playlists.moveTrack(id, from, to > from ? to + 1 : to, snapshotId, function(done, snapshot) {
            if (id !== root.itemId) return
            if (!done) root.load() // a ordem local não vale mais: recarrega a do Spotify
            else if (snapshot) root.snapshotId = snapshot
        })
    }

    // Rola a lista enquanto o ponteiro arrastado está perto da borda de cima ou de baixo.
    Timer {
        interval: 16
        repeat: true
        running: root.dragIndex >= 0
        onTriggered: {
            const top = stickyBar.opacity > 0.5 ? 144 : 48   // a barra fixa e as colunas cobrem o topo
            const bottom = list.height - 48
            let dy = 0
            if (root.dragY < top) dy = -Math.ceil((top - root.dragY) / 4)
            else if (root.dragY > bottom) dy = Math.ceil((root.dragY - bottom) / 4)
            if (dy === 0) return
            const maxY = list.originY + list.contentHeight - list.height
            list.contentY = Math.max(list.originY, Math.min(maxY, list.contentY + dy))
            root.updateDragTarget()
        }
    }

    Connections {
        target: Playlists
        // Música adicionada a esta playlist pelo menu de faixa, de qualquer tela.
        function onContentChanged(playlistId) {
            if (root.kind === "playlist" && playlistId === root.itemId) root.load()
        }
    }

    function playFrom(index) {
        if(mixTouched||listShaken||randomPlayback||discoveryPlayback){if(nextUrl!==""&&trackModel.count<fullLoadMax)Nav.toast(qsTr("Carregando a seleção inteira para aplicar os modos; a música começa em seguida."));const uri=trackModel.get(index)?trackModel.get(index).uri:"";ensureAll(function(){let at=index;for(let i=0;i<trackModel.count;i++)if(trackModel.get(i).uri===uri){at=i;break}App.listeningMix.play(root.mixRows(),at,root.randomPlayback,root.discoveryPlayback,root.kind==="album")});return}

        const row = trackModel.get(index)
        if (kind === "liked" && playUri === "") {
            // perfil ainda não carregou: toca a lista carregada
            const uris = []
            for (let i = 0; i < trackModel.count; ++i) uris.push(trackModel.get(i).uri)
            App.player.playUris(uris, index)
            return
        }
        // playlist: posição (aguenta faixas repetidas); álbum/curtidas: URI da faixa
        if (kind === "playlist")
            App.player.playContext(playUri, "", index, root.title)
        else
            App.player.playContext(playUri, row ? row.uri : "", row ? -1 : 0, root.title)
    }

    function playAll() {
        if (isCurrentContext&&!mixTouched) { App.player.togglePlay(); return }
        if (trackModel.count > 0) playFrom(root.randomPlayback?Math.floor(Math.random()*trackModel.count):0)
        else if (playUri !== "") App.player.playContext(playUri, "", -1, root.title)
    }

    // Playlist, curtidas ou álbum inteiro na fila (0.20.0: também álbuns). O carregamento para no teto
    // da fila; sourceTotal diz ao Player quantas a coleção tinha, para o aviso de limite excedido.
    function addPlaylistToQueue() {
        ensureMix(function() {
            const rows = root.mixRows()
            const more = root.nextUrl !== ""
            App.player.insertTracksInQueueFrom(rows, 2, more ? Math.max(root.totalTracks, rows.length + 1) : rows.length)
        })
    }

    function setVisibility(makePublic) {
        const id = itemId
        Playlists.setPublic(id, makePublic, function(confirmed) {
            if (id !== root.itemId || confirmed === null) return
            root.isPublic = confirmed
            root.typeLabel = confirmed ? qsTr("Playlist") : qsTr("Playlist fora do perfil")
        })
    }

    function openInSpotify() {
        const id = root.itemId
        if (!Qt.openUrlExternally("spotify:playlist:" + id))
            Qt.openUrlExternally("https://open.spotify.com/playlist/" + id)
        Nav.toast(qsTr("No Spotify, abra o menu ⋯ da playlist para torná-la privada ou pública."))
    }

    function shareCollection() {
        const count = root.totalTracks >= 0 ? (root.totalTracks === 1 ? qsTr("1 música") : qsTr("%1 músicas").arg(root.totalTracks)) : ""
        const by = root.ownerName !== "" ? root.ownerName : ""
        collectionShare.presentCollection({
            title: root.title,
            subtitle: [by, count].filter(x => x !== "").join(" · "),
            image: root.imageUrl,
            link: root.kind === "liked" ? "" : "https://open.spotify.com/" + root.kind + "/" + root.itemId,
            kind: root.kind === "album" ? qsTr("álbum") : qsTr("playlist")
        })
    }

    function titleSize() {
        const len = title.length
        const w = list.width
        if (len < 14 && w > 900) return 88
        if (len < 22 && w > 800) return 64
        if (len < 40) return 44
        return 32
    }

    // ------------------------------------------------------------ fundo
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: -Math.min(list.contentY - list.originY, 600) * 0.3
        height: 560
        gradient: Gradient {
            GradientStop { position: 0; color: root.tint }
            GradientStop { position: 0.55; color: Qt.darker(root.tint, 2.2) }
            GradientStop { position: 1; color: Theme.panel }
        }
    }

    // ------------------------------------------------------------ lista
    ListView {
        id: list
        visible: root.loadError === "" || trackModel.count > 0
        anchors.fill: parent
        model: trackModel
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        cacheBuffer: 800
        ScrollBar.vertical: ThinScrollBar { }
        moveDisplaced: Transition { NumberAnimation { property: "y"; duration: 120; easing.type: Easing.OutQuad } }

        onContentYChanged: {
            if (contentY + height > contentHeight + originY - 1200)
                root.loadMore()
        }

        header: Column {
            width: list.width

            // Capa + título
            Item {
                width: parent.width
                height: 340

                Item {
                    id: coverBox
                    x: 24
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 24
                    width: Math.min(232, list.width * 0.22)
                    height: width

                    Rectangle {   // sombra simples
                        anchors.fill: parent
                        anchors.topMargin: 6
                        anchors.leftMargin: 3
                        anchors.rightMargin: -3
                        anchors.bottomMargin: -10
                        radius: 6
                        color: Qt.rgba(0, 0, 0, 0.45)
                    }
                    Cover {
                        anchors.fill: parent
                        visible: root.kind !== "liked"
                        source: root.imageUrl
                    }
                    LikedArt {
                        anchors.fill: parent
                        visible: root.kind === "liked"
                    }
                }

                Column {
                    anchors.left: coverBox.right
                    anchors.leftMargin: 24
                    anchors.right: parent.right
                    anchors.rightMargin: 24
                    anchors.bottom: coverBox.bottom
                    spacing: 8

                    Label {
                        text: root.typeLabel
                        color: Theme.textPrimary
                        font.pixelSize: 14
                    }
                    Label {
                        width: parent.width
                        text: root.title
                        color: Theme.textPrimary
                        font.pixelSize: root.titleSize()
                        font.weight: Font.Black
                        font.letterSpacing: -1
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        lineHeight: 0.95
                        MouseArea {
                            anchors.fill: parent
                            enabled: root.isOwner
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: detailsDialog.openFor(root.title, root.description)
                        }
                    }
                    Label {
                        visible: root.description !== ""
                        width: parent.width
                        text: root.description
                        color: Qt.rgba(1, 1, 1, 0.7)
                        font.pixelSize: 14
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        textFormat: Text.StyledText
                        elide: Text.ElideRight
                        color: Qt.rgba(1, 1, 1, 0.7)
                        font.pixelSize: 14
                        text: {
                            const parts = []
                            if (root.ownerName) parts.push("<b><font color='#ffffff'>" + root.ownerName + "</font></b>")
                            if (root.year) parts.push(root.year)
                            if (root.followerCount >= 0) parts.push(root.followerCount.toLocaleString() + qsTr(" seguidores"))
                            if (root.popularity >= 0) parts.push(qsTr("Popularidade %1/100").arg(root.popularity))
                            if (root.totalTracks >= 0) parts.push(root.totalTracks + (root.totalTracks === 1 ? qsTr(" música") : qsTr(" músicas")))
                            if (root.totalDurationMs > 0 && (root.kind === "album" || trackModel.count >= root.totalTracks))
                                parts.push(Theme.formatLongDuration(root.totalDurationMs))
                            return parts.join(" • ")
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: root.artistId !== ""
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: Nav.go("artist", { id: root.artistId })
                        }
                    }
                }
            }

            // Barra de ações
            Item {
                width: parent.width
                height: root.mixTouched ? 140 : 104
                Label{anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:8;anchors.leftMargin:24;color:Theme.textSecondary;font.pixelSize:12;wrapMode:Text.WordWrap;visible:root.mixTouched;text:App.listeningMix.status || "Ordem temporária • Reproduzir aplica os modos selecionados. A playlist salva permanece na ordem original."}

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.2) }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }

                Row {
                    x: 24
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 24

                    PlayButton {
                        anchors.verticalCenter: parent.verticalCenter
                        diameter: 56
                        playing: root.isCurrentContext && App.player.isPlaying
                        onClicked: root.playAll()
                    }
                    Personal.ActionIcon {anchors.verticalCenter:parent.verticalCenter;symbol:"shake";description:"Shake: sortear ordem; segure para restaurar";filled:root.listShaken;enabled:!root.loading&&!root.loadingMix;onClicked:root.shakeList();onPressAndHold:root.restoreOrder()}
                    Personal.ActionIcon {anchors.verticalCenter:parent.verticalCenter;symbol:"random";description:"Reprodução aleatória";filled:root.randomPlayback;onClicked:{App.listeningMix.cancel();root.pendingMix=null;root.loadingMix=false;root.mixTouched=true;root.randomPlayback=!root.randomPlayback;root.applyToPlaying()}}
                    Personal.ActionIcon {anchors.verticalCenter:parent.verticalCenter;symbol:"discover";description:"Descoberta 2+1: aplica na fila se esta seleção estiver tocando; senão, no Reproduzir";filled:root.discoveryPlayback;onClicked:{App.listeningMix.cancel();root.pendingMix=null;root.loadingMix=false;root.mixTouched=true;root.discoveryPlayback=!root.discoveryPlayback;if(!root.applyToPlaying())Nav.toast(root.discoveryPlayback?"Descoberta 2+1 ativada. Use Reproduzir para montar a nova fila.":"Descoberta desativada para a próxima reprodução.")}}
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.kind === "album" || root.kind === "playlist"
                        iconSize: 30
                        fillPath: root.saved ? Icons.heart : ""
                        strokePath: root.saved ? "" : Icons.heart
                        strokeWidth: 1.6
                        active: root.saved
                        tooltip: root.saved ? qsTr("Remover de Sua Biblioteca") : qsTr("Salvar em Sua Biblioteca")
                        onClicked: root.toggleSaved()
                    }
                    Personal.ActionIcon{anchors.verticalCenter:parent.verticalCenter;symbol:"chart";description:root.showListening?"Ocultar estatísticas":"Mostrar estatísticas";filled:root.showListening;onClicked:root.showListening=!root.showListening}
                    IconButton {
                        id: moreButton
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.uri !== ""
                        iconSize: 28
                        fillPath: Icons.dotsF
                        tooltip: qsTr("Mais opções")
                        onClicked: pageMenu.popup(moreButton, 0, moreButton.height)
                    }
                }
            }

            Row {
                x: 24
                spacing: 8
                visible: root.contentsAvailable && trackModel.count > 0
                Button {
                    id: sortButton
                    objectName: "collectionSort"
                    text: "↑↓ " + qsTr("Ordenar: %1").arg(root.sortLabel(root.sortMode, root.sortDescending))
                    highlighted: root.sortMode !== "original"
                    onClicked: sortMenu.popup(sortButton, 0, sortButton.height)
                    Menu {
                        id: sortMenu
                        Repeater {
                            model: root.sortModes
                            MenuItem {
                                required property var modelData
                                text: modelData.id === root.sortMode && modelData.id !== "original"
                                      ? root.sortLabel(modelData.id, root.sortDescending) + qsTr("  (clique para inverter)") : modelData.label
                                checkable: true
                                checked: modelData.id === root.sortMode
                                onTriggered: root.chooseSort(modelData.id)
                            }
                        }
                    }
                }
                Label { anchors.verticalCenter: parent.verticalCenter; visible: root.sortStatus !== ""; text: root.sortStatus; color: Theme.textSecondary; font.pixelSize: 12 }
            }
            Label{visible:root.showListening;x:24;width:parent.width-48;wrapMode:Text.Wrap;font.pixelSize:16;color:"#7ddbff";text:{root.journalRevision;const s=App.music.summary("album",root.ownerName+"|"+root.title);return(s.plays||0)+" escutas · "+((s.ms||0)/60000).toFixed(1)+" min · "+(s.tracks||0)+" músicas"}MouseArea{anchors.fill:parent;onClicked:{const rows=App.music.statistics(180,"albums").rows;listeningDetail.report=rows.find(r=>r.id===root.ownerName+"|"+root.title)||{};listeningDetail.open()}}}
            // Aviso de playlist sem conteúdo disponível
            Rectangle {
                visible: !root.contentsAvailable
                x: 24
                width: parent.width - 48
                height: visible ? unavailable.implicitHeight + 32 : 0
                radius: 8
                color: Qt.rgba(1, 1, 1, 0.06)
                Label {
                    id: unavailable
                    anchors.fill: parent
                    anchors.margins: 16
                    wrapMode: Text.WordWrap
                    color: Theme.textSecondary
                    font.pixelSize: 14
                    text: qsTr("O Spotify só libera a lista de faixas de playlists suas ou colaborativas para apps em modo de desenvolvimento. Você ainda pode tocar esta playlist com o botão acima, e as faixas aparecem na fila e no player.")
                }
            }

            // Cabeçalho das colunas
            ColumnHeader {
                visible: root.contentsAvailable
                x: 24
                width: parent.width - 48
            }
        }

        delegate: TrackRow {
            id: row
            required property int index
            required property string uri
            required property string name
            required property string artistsText
            required property string artistId
            required property string artistsJson
            required property string albumId
            required property bool explicit
            required property int popularity
            required property double playCount
            // propriedades que já existem no TrackRow: só marcamos como "required"
            required album
            required coverUrl
            required durationMs
            required addedAt

            x: 24
            width: list.width - 48
            number: index + 1
            showStats:root.showListening
            listening:{root.journalRevision;return App.music.summary("track","Spotify|||"+uri)}
            title: name
            artists: artistsText
            explicitContent: explicit
            catalogStats: {
                const revision = App.catalogStats ? App.catalogStats.revision : 0
                const plays = playCount >= 0 ? playCount : (App.catalogStats ? App.catalogStats.plays(uri) : -1)
                return plays >= 0 ? App.catalogStats.compact(plays) + qsTr(" plays") : (popularity >= 0 ? qsTr("Popularidade %1/100").arg(popularity) : "")
            }
            showCover: root.kind !== "album"
            showAlbum: root.kind !== "album" && width > 640
            showAdded: root.kind !== "album"
            showFavorite: true
            liked: {root.journalRevision;return root.likedAt(index)}
            onFavoriteRequested: root.favoriteAt(index)
            isCurrent: App.player.trackUri === uri
            isPlaying: App.player.isPlaying
            selected: list.currentIndex === index
            onSelectRequested: list.currentIndex = index
            draggable: root.kind === "playlist" && root.owned && root.sortMode === "original" && !root.listShaken && !root.loadingMix
            dragging: root.dragIndex === index
            onDragStarted: root.dragStart(index)
            onDragMoved: (sx, sy) => root.dragMove(sx, sy)
            onDragEnded: (canceled) => root.dragEnd(canceled)
            onPlay: root.playFrom(index)
            onArtistClicked: if (artistId) Nav.go("artist", { id: artistId })
            onAlbumClicked: if (albumId) Nav.go("album", { id: albumId })
            onMenuRequested: (mx, my) => {
                const track = { uri: uri, name: name, album: album, albumId: albumId,
                                coverUrl: coverUrl, durationMs: durationMs, artists: JSON.parse(artistsJson) }
                if (root.kind === "playlist" && root.owned) {
                    const trackUri = uri
                    track.removeFromPlaylist = function() { root.removeTrack(trackUri) }
                }
                Nav.trackMenuRequested(track, row, mx, my)
            }
        }

        footer: Column {
            width: list.width
            topPadding: 16
            bottomPadding: 48
            spacing: 4

            Label {
                width: parent.width - 48
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.loadError !== ""
                text: root.loadError
                wrapMode: Text.WordWrap
                color: Theme.textSecondary
            }
            Button {
                visible: root.loadError !== ""
                text: qsTr("Tentar novamente")
                anchors.horizontalCenter: parent.horizontalCenter
                onClicked: root.retryFailed()
            }
            BusyIndicator {
                anchors.horizontalCenter: parent.horizontalCenter
                running: root.loading
                visible: running
            }
            Label {
                visible: root.kind === "playlist" && root.owned && root.contentsAvailable && !root.loading
                         && trackModel.count === 0
                x: 24
                width: parent.width - 48
                wrapMode: Text.WordWrap
                text: qsTr("Sua playlist está vazia. Para pôr músicas nela, use “Adicionar à playlist” no menu (⋯) de qualquer música.")
                color: Theme.textSecondary
                font.pixelSize: 14
            }
            Label {
                visible: root.kind === "album" && root.releaseDate !== ""
                x: 24
                text: {
                    const d = new Date(root.releaseDate + "T12:00:00")
                    if (isNaN(d.getTime()) || root.releaseDate.length < 10) return root.releaseDate
                    return Theme.formatDate(d, true)
                }
                color: Theme.textSecondary
                font.pixelSize: 14
            }
            Label {
                visible: root.kind === "album" && root.copyright !== ""
                x: 24
                width: parent.width - 48
                text: root.copyright
                color: Theme.textSecondary
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }
        }
    }

    Rectangle {
        objectName: "collectionLoadFailure"
        visible: root.loadError !== "" && trackModel.count === 0
        anchors.centerIn: parent
        width: Math.min(560, root.width - 48)
        height: failureContent.implicitHeight + 32
        radius: 12
        color: Theme.panel
        Column {
            id: failureContent
            x: 16; y: 16; width: parent.width - 32; spacing: 16
            Label {
                width: parent.width
                text: qsTr("Não foi possível abrir esta seleção")
                color: Theme.textPrimary
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                objectName: "collectionLoadError"
                width: parent.width
                text: root.loadError
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Button {
                objectName: "collectionRetry"
                text: qsTr("Tentar novamente")
                onClicked: root.retryFailed()
            }
        }
    }

    // ------------------------------------------------------------ barra fixa ao rolar
    Rectangle {
        id: stickyBar
        readonly property real scrolled: list.contentY - list.originY
        anchors.left: parent.left
        anchors.right: parent.right
        height: 64
        color: Qt.darker(root.tint, 1.6)
        opacity: Math.max(0, Math.min(1, (scrolled - 280) / 60))
        visible: opacity > 0 && list.visible

        Row {
            x: 24
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12
            PlayButton {
                diameter: 44
                anchors.verticalCenter: parent.verticalCenter
                playing: root.isCurrentContext && App.player.isPlaying
                onClicked: root.playAll()
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: root.title
                color: Theme.textPrimary
                font.pixelSize: 24
                font.weight: Font.Bold
                elide: Text.ElideRight
                width: Math.min(implicitWidth, stickyBar.width - 120)
            }
        }

        // cabeçalho de colunas fixo
        ColumnHeader {
            visible: root.contentsAvailable && stickyBar.scrolled > 440
            anchors.top: parent.bottom
            x: 24
            width: parent.width - 48
            Rectangle { anchors.fill: parent; anchors.leftMargin: -24; anchors.rightMargin: -24; z: -1; color: Theme.panel }
        }
    }

    // ------------------------------------------------------------ menu ⋯ e diálogos
    DarkMenu {
        id: pageMenu

        DarkMenuItem {
            objectName: "collectionEnqueue"
            text: root.kind === "album" ? qsTr("Adicionar álbum à fila") : qsTr("Adicionar playlist à fila")
            visible: (root.kind === "playlist" || root.kind === "liked" || root.kind === "album") && root.contentsAvailable
            height: visible ? implicitHeight : 0
            enabled: !root.loading && !root.loadingMix && trackModel.count > 0
            onTriggered: root.addPlaylistToQueue()
        }
        DarkMenuItem {
            text: qsTr("Editar detalhes")
            visible: root.isOwner
            height: visible ? implicitHeight : 0
            onTriggered: detailsDialog.openFor(root.title, root.description)
        }
        DarkMenuItem {
            objectName: "collectionVisibility"
            text: root.isPublic ? qsTr("Ocultar do perfil no Spotify") : qsTr("Mostrar no perfil no Spotify")
            visible: root.isOwner && root.kind === "playlist"
            height: visible ? implicitHeight : 0
            onTriggered: root.setVisibility(!root.isPublic)
        }
        DarkMenuItem {
            // A privacidade do app Spotify (playlist privada) não existe na Web API: abre a playlist lá.
            objectName: "collectionPrivacy"
            text: qsTr("Privacidade no app do Spotify…")
            visible: root.isOwner && root.kind === "playlist" && /^[A-Za-z0-9]{22}$/.test(root.itemId)
            height: visible ? implicitHeight : 0
            onTriggered: root.openInSpotify()
        }
        DarkMenuItem {
            text: qsTr("Excluir")
            visible: root.isOwner
            height: visible ? implicitHeight : 0
            onTriggered: deleteDialog.open()
        }
        DarkMenuItem {
            objectName: "collectionShare"
            text: qsTr("Compartilhar link e cartão…")
            visible: root.kind === "playlist" || root.kind === "album"
            height: visible ? implicitHeight : 0
            onTriggered: root.shareCollection()
        }
        DarkMenuItem {
            objectName: "collectionExport"
            text: qsTr("Exportar TXT ou CSV…")
            visible: root.kind === "playlist" && root.owned && root.contentsAvailable
            height: visible ? implicitHeight : 0
            onTriggered: exportDialog.openWith(["spotify:" + root.itemId])
        }
        DarkMenuItem {
            text: qsTr("Copiar link")
            onTriggered: {
                App.copyToClipboard("https://open.spotify.com/" + root.kind + "/" + root.itemId)
                Nav.toast(qsTr("Link copiado"))
            }
        }
    }

    ModalDialog {
        id: detailsDialog
        title: qsTr("Editar detalhes")

        function openFor(name, description) {
            nameField.text = name
            descriptionField.text = description
            open()
            nameField.forceActiveFocus()
            nameField.selectAll()
        }
        function save() {
            const name = nameField.text.trim()
            if (name === "") return
            root.saveDetails(name, descriptionField.text.trim())
            close()
        }

        TextField {
            id: nameField
            width: parent.width
            height: 44
            leftPadding: 12
            placeholderText: qsTr("Nome da playlist")
            placeholderTextColor: Theme.textMuted
            color: Theme.textPrimary
            font.pixelSize: 15
            maximumLength: 100
            selectByMouse: true
            onAccepted: detailsDialog.save()
            background: Rectangle {
                radius: 4
                color: Qt.rgba(1, 1, 1, 0.07)
                border.width: nameField.activeFocus ? 1 : 0
                border.color: Theme.textMuted
            }
        }
        TextArea {
            id: descriptionField
            width: parent.width
            height: 112
            padding: 12
            placeholderText: qsTr("Adicione uma descrição (opcional)")
            placeholderTextColor: Theme.textMuted
            color: Theme.textPrimary
            font.pixelSize: 14
            wrapMode: TextArea.Wrap
            selectByMouse: true
            background: Rectangle {
                radius: 4
                color: Qt.rgba(1, 1, 1, 0.07)
                border.width: descriptionField.activeFocus ? 1 : 0
                border.color: Theme.textMuted
            }
        }

        buttons: [
            PillButton {
                primary: false
                text: qsTr("Cancelar")
                onClicked: detailsDialog.close()
            },
            PillButton {
                text: qsTr("Salvar")
                enabled: nameField.text.trim() !== ""
                onClicked: detailsDialog.save()
            }
        ]
    }

    Personal.SongShareDialog { id: collectionShare; objectName: "collectionShareDialog"; parent: Overlay.overlay }
    PlaylistExportDialog { id: exportDialog }

    ModalDialog {
        id: deleteDialog
        title: qsTr("Excluir de Sua Biblioteca?")

        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.StyledText
            color: Theme.textSecondary
            font.pixelSize: 14
            text: qsTr("Isso vai excluir <b>%1</b> de Sua Biblioteca.").arg(root.title.replace(/&/g, "&amp;").replace(/</g, "&lt;"))
        }

        buttons: [
            PillButton {
                primary: false
                text: qsTr("Cancelar")
                onClicked: deleteDialog.close()
            },
            PillButton {
                text: qsTr("Excluir")
                onClicked: {
                    deleteDialog.close()
                    root.deletePlaylist()
                }
            }
        ]
    }

    component ColumnHeader: Item {
        height: 40
        readonly property bool showAlbum: root.kind !== "album" && width > 640
        readonly property bool showAdded: root.kind !== "album" && width > 820
        readonly property real albumWidth: showAlbum ? Math.max(0, (width - 48 - 112 - (root.kind !== "album" ? 150 : 0)) * 0.38) : 0

        Label { x: 0; width: 48; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: "#"; color: Theme.textSecondary; font.pixelSize: 14 }
        Label { x: 48; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Título"); color: Theme.textSecondary; font.pixelSize: 14 }
        Label {
            visible: parent.showAlbum
            x: parent.width - 112 - (parent.showAdded ? 150 : 0) - parent.albumWidth
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Álbum"); color: Theme.textSecondary; font.pixelSize: 14
        }
        Label {
            visible: parent.showAdded
            x: parent.width - 112 - 150
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Adicionada em"); color: Theme.textSecondary; font.pixelSize: 14
        }
        Icon {
            anchors.right: parent.right
            anchors.rightMargin: 76
            anchors.verticalCenter: parent.verticalCenter
            size: 16
            strokePath: Icons.clockS
            strokeWidth: 1.8
            color: Theme.textSecondary
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.divider }
    }
}
