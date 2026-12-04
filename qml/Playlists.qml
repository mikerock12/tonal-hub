pragma Singleton
import QtQuick

// Criar e editar playlists, e a permissão que isso exige. As telas só chamam estas funções; Sua Biblioteca e a
// página aberta se atualizam pelos sinais. Endpoints de fev/2026: POST /me/playlists, PUT /playlists/{id},
// POST/DELETE/PUT /playlists/{id}/items e DELETE /me/library (excluir).
QtObject {
    id: playlists

    // Playlists em que dá para pôr músicas (suas ou colaborativas): [{ id, uri, name }].
    // Quem preenche é a LibraryPanel, que já busca /me/playlists.
    property var editable: []

    // Ação que espera a pessoa autorizar o Tonal de novo (ver withPermission).
    property var pending: null

    // A lista de playlists mudou (criou, renomeou, excluiu): a LibraryPanel busca de novo.
    signal listChanged()
    // As faixas de uma playlist mudaram fora da página dela (ex.: "Adicionar à playlist").
    signal contentChanged(string playlistId)
    // Falta a permissão de editar playlists: o Main.qml mostra o aviso.
    signal permissionNeeded()
    signal textImportRequested()

    // Quem entrou antes de o Tonal pedir playlist-modify-private não pode editar. A ação fica guardada e roda
    // quando a nova autorização chegar (o Main.qml chama runPending).
    function withPermission(action) {
        if (App.auth.canEditPlaylists) {
            action()
            return
        }
        pending = action
        permissionNeeded()
    }

    function runPending() {
        const action = pending
        pending = null
        if (action) action()
    }

    function ok(status) { return status >= 200 && status < 300 }

    // Cria "Minha playlist nº N", privada, e devolve a playlist ao callback.
    function create(callback) {
        withPermission(function() {
            const name = qsTr("Minha playlist nº %1").arg(playlists.editable.length + 1)
            App.api.call("POST", "/me/playlists", {}, { name: name, "public": false }, function(status, p) {
                if (!playlists.ok(status) || !p || !p.id) {
                    Nav.toast(qsTr("Não consegui criar a playlist"))
                    return
                }
                playlists.listChanged()
                if (callback) callback(p)
            })
        })
    }

    // fields: { name, description }. A visibilidade tem a própria função (setPublic), que confere o resultado.
    // Edição de nome/descrição: só os campos que mudaram, já limpos (App.cleanPlaylistDetails). Se o
    // Spotify recusar com HTTP 400 um pedido que leva a descrição, tenta salvar só o nome e diz isso.
    // callback(done, savedFields)
    function update(id, fields, callback) {
        withPermission(function() {
            App.api.call("PUT", "/playlists/" + id, {}, fields, function(status) {
                if (playlists.ok(status)) {
                    playlists.listChanged()
                    if (callback) callback(true, fields)
                    return
                }
                if (status === 400 && fields.description !== undefined && fields.name !== undefined) {
                    App.api.call("PUT", "/playlists/" + id, {}, { name: fields.name }, function(retry) {
                        const saved = playlists.ok(retry)
                        if (saved) playlists.listChanged()
                        Nav.toast(saved ? qsTr("Nome salvo. O Spotify recusou a nova descrição (HTTP 400).")
                                        : qsTr("O Spotify recusou a edição da playlist (HTTP %1).").arg(retry))
                        if (callback) callback(saved, saved ? { name: fields.name } : {})
                    })
                    return
                }
                Nav.toast(status === 400 && fields.description !== undefined
                          ? qsTr("O Spotify recusou a nova descrição (HTTP 400).")
                          : qsTr("Não consegui salvar a playlist (HTTP %1).").arg(status))
                if (callback) callback(false, {})
            })
        })
    }

    // 0.20.0: campo "public" da Web API. Para o Spotify ele diz só se a playlist aparece no perfil e na
    // busca; a playlist "privada" do app do Spotify é outra configuração, que a API não lê nem altera.
    // O Spotify já respondeu 200 mantendo o valor antigo, então a playlist é lida de novo.
    // callback(confirmado): true no perfil, false fora do perfil, null se não deu para conferir.
    function setPublic(id, makePublic, callback) {
        withPermission(function() {
            App.api.call("PUT", "/playlists/" + id, {}, { "public": makePublic }, function(status) {
                if (!playlists.ok(status)) {
                    Nav.toast(qsTr("Não consegui mudar a exibição no perfil (HTTP %1)").arg(status))
                    if (callback) callback(null)
                    return
                }
                App.api.call("GET", "/playlists/" + id, { fields: "public" }, null, function(check, p) {
                    const known = check === 200 && p && (p["public"] === true || p["public"] === false)
                    const confirmed = known ? p["public"] === true : null
                    if (confirmed === makePublic)
                        Nav.toast(makePublic ? qsTr("A playlist agora aparece no seu perfil do Spotify")
                                             : qsTr("A playlist saiu do seu perfil do Spotify. Para torná-la privada, use o app do Spotify."))
                    else if (confirmed === null)
                        Nav.toast(qsTr("Pedido aceito pelo Spotify, mas não deu para conferir o perfil agora."))
                    else
                        Nav.toast(makePublic ? qsTr("O Spotify respondeu, mas a playlist continua fora do perfil.")
                                             : qsTr("O Spotify respondeu, mas a playlist continua no perfil. Tente de novo mais tarde."))
                    playlists.listChanged()
                    if (callback) callback(confirmed)
                })
            })
        })
    }

    // 0.20.0: põe um álbum ou uma playlist inteira na fila, sem trocar a música atual. Carrega as páginas
    // só até o teto da fila (App.player.queueMaxEntries()); o Player adiciona o que cabe e avisa quantas.
    property int queueLoadSerial: 0
    function enqueueCollection(kind, id, name) {
        if (!id || (kind !== "album" && kind !== "playlist")) return
        const serial = ++queueLoadSerial
        const max = App.player.queueMaxEntries()
        const rows = []
        let total = -1
        let albumInfo = null
        Nav.toast(kind === "album" ? qsTr("Carregando as músicas do álbum…") : qsTr("Carregando as músicas da playlist…"))
        function done(more) {
            if (!rows.length) { Nav.toast(qsTr("Nenhuma música disponível para a fila em %1.").arg(name || "")); return }
            const cut = more && rows.length >= max
            App.player.insertTracksInQueueFrom(rows, 2, cut ? Math.max(total, rows.length + 1) : rows.length)
        }
        function take(items, wrapped) {
            for (const e of (items || [])) {
                if (rows.length >= max) break
                const t = wrapped ? (e && (e.item || e.track)) : e
                if (!t || !t.uri || t.uri.indexOf("spotify:track:") !== 0) continue
                if (!t.album && albumInfo) t.album = albumInfo
                rows.push(t)
            }
        }
        function page(path, query, wrapped) {
            App.api.call("GET", path, query, null, function(status, data) {
                if (serial !== playlists.queueLoadSerial) return
                if (status !== 200 || !data) { Nav.toast(qsTr("Não consegui carregar as músicas (HTTP %1).").arg(status)); return }
                if (kind === "album" && data.tracks) {          // GET /albums/{id}: álbum com a 1ª página
                    albumInfo = { id: data.id, name: data.name, images: data.images, release_date: data.release_date }
                    total = data.tracks.total !== undefined ? data.tracks.total : (data.total_tracks || -1)
                    data = data.tracks
                } else if (data.total !== undefined) {
                    total = data.total
                }
                take(data.items, wrapped)
                if (data.next && rows.length < max) page(data.next, {}, wrapped)
                else done(!!data.next)
            })
        }
        if (kind === "album") page("/albums/" + id, {}, false)
        else page("/playlists/" + id + "/items", { limit: 50 }, true)
    }

    // Excluir a própria playlist é tirá-la da biblioteca, como no app oficial.
    function remove(uri, callback) {
        withPermission(function() {
            App.api.call("DELETE", "/me/library", { uris: uri }, null, function(status) {
                const done = playlists.ok(status)
                Nav.toast(done ? qsTr("Playlist excluída") : qsTr("Não consegui excluir a playlist"))
                if (done) playlists.listChanged()
                if (callback) callback(done)
            })
        })
    }

    // playlist: { id, name }
    function addTracks(playlist, uris) {
        withPermission(function() {
            App.api.call("POST", "/playlists/" + playlist.id + "/items", {}, { uris: uris }, function(status) {
                const done = playlists.ok(status)
                Nav.toast(done ? qsTr("Adicionada a %1").arg(playlist.name) : qsTr("Não consegui adicionar à playlist"))
                if (done) playlists.contentChanged(playlist.id)
            })
        })
    }

    function createWithTracks(uris) {
        create(function(p) { playlists.addTracks({ id: p.id, name: p.name }, uris) })
    }

    // Tira todas as ocorrências da faixa. callback(ok, snapshotId)
    function removeTrack(id, uri, snapshotId, callback) {
        withPermission(function() {
            const body = { items: [{ uri: uri }] }
            if (snapshotId) body.snapshot_id = snapshotId
            App.api.call("DELETE", "/playlists/" + id + "/items", {}, body, function(status, data) {
                const done = playlists.ok(status)
                Nav.toast(done ? qsTr("Removida desta playlist") : qsTr("Não consegui remover a música"))
                if (callback) callback(done, done && data ? (data.snapshot_id || "") : "")
            })
        })
    }

    // insertBefore conta as posições de antes da mudança (mover a 1ª para o fim de 10 faixas: 0 → 10).
    // callback(ok, snapshotId)
    function moveTrack(id, from, insertBefore, snapshotId, callback) {
        withPermission(function() {
            const body = { range_start: from, insert_before: insertBefore, range_length: 1 }
            if (snapshotId) body.snapshot_id = snapshotId
            App.api.call("PUT", "/playlists/" + id + "/items", {}, body, function(status, data) {
                const done = playlists.ok(status)
                if (!done) Nav.toast(qsTr("Não consegui mover a música"))
                if (callback) callback(done, done && data ? (data.snapshot_id || "") : "")
            })
        })
    }
}
