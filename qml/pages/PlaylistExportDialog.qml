import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

// 0.20.0: escolher playlists salvas (biblioteca pessoal e conta Spotify) e exportar em TXT ou CSV.
// O formato vem do núcleo C++ compartilhado com o Android (src/playlist/PlaylistExport.cpp) e a
// gravação de App.exportPlaylists: um arquivo por playlist, sem sobrescrever nada.
// O Spotify (fev/2026) só entrega as músicas de playlists suas ou colaborativas; as demais
// aparecem desmarcadas e com o motivo. Ler o catálogo é só GET: nada muda na conta.
Dialog {
    id: root
    objectName: "playlistExportDialog"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(740, parent ? parent.width - 32 : 700)
    height: Math.min(740, parent ? parent.height - 32 : 700)
    modal: true
    title: qsTr("Exportar playlists salvas")
    palette.window: "#141517"; palette.windowText: "#f5f5f5"; palette.text: "#f5f5f5"; palette.base: "#20252d"
    palette.button: "#263440"; palette.buttonText: "#f5f5f5"
    background: Rectangle { color: "#141517"; radius: 18 }

    // Fontes injetáveis: o app real usa os singletons; o teste QML passa objetos sintéticos.
    property var app: typeof App !== "undefined" ? App : null
    property var nav: typeof Nav !== "undefined" ? Nav : null
    property var entries: []
    property var preset: []
    property bool loadingList: false
    property bool working: false
    property string status: ""
    property string spotifyStatus: ""
    property url lastFolder: ""
    property int serial: 0
    readonly property int checkedCount: entries.filter(e => e.checked).length

    function plural(n, one, many) { return n === 1 ? one : many.arg(n) }
    function openWith(keys) { preset = keys || []; status = ""; lastFolder = ""; open(); reload() }
    onClosed: { serial++; working = false }

    function setChecked(key, on) { entries = entries.map(e => e.key === key ? Object.assign({}, e, { checked: on && e.exportable }) : e) }
    function setAll(on) { entries = entries.map(e => Object.assign({}, e, { checked: on && e.exportable })) }

    function reload() {
        const s = ++serial
        const list = []
        const personal = root.app.music ? root.app.music.playlists : []
        for (let i = 0; i < personal.length; ++i) {
            const p = personal[i]
            const details = root.app.music.playlistDetails(p.id) || {}
            const key = "personal:" + p.id
            list.push({ key: key, source: "personal", id: p.id, name: p.name || qsTr("Playlist sem nome"),
                        description: details.description || "", owner: "", visibility: "",
                        uri: details.spotifyId ? "spotify:playlist:" + details.spotifyId : "",
                        detail: qsTr("Biblioteca pessoal deste computador"), exportable: true, reason: "",
                        checked: preset.indexOf(key) >= 0 })
        }
        entries = list
        spotifyStatus = ""
        if (!root.app.auth.authenticated) { spotifyStatus = qsTr("Entre na conta Spotify para listar também as playlists da conta."); return }
        loadingList = true
        spotifyPage("/me/playlists", { limit: 50 }, s)
    }

    function spotifyPage(path, query, s) {
        root.app.api.call("GET", path, query, null, function(status, data) {
            if (s !== root.serial) return
            if (status !== 200 || !data) {
                root.loadingList = false
                root.spotifyStatus = qsTr("Não consegui listar as playlists da conta Spotify (HTTP %1).").arg(status)
                return
            }
            const meId = root.nav && root.nav.me ? root.nav.me.id : ""
            const add = []
            for (const p of (data.items || [])) {
                if (!p || !p.id) continue
                const key = "spotify:" + p.id
                const mine = !!p.collaborative || (meId !== "" && p.owner && p.owner.id === meId)
                const total = p.items && p.items.total !== undefined ? p.items.total : (p.tracks && p.tracks.total !== undefined ? p.tracks.total : -1)
                add.push({ key: key, source: "spotify", id: p.id, name: p.name || "", description: (p.description || "").replace(/<[^>]*>/g, ""),
                           owner: p.owner ? (p.owner.display_name || p.owner.id || "") : "", uri: p.uri || "",
                           visibility: p["public"] === true ? qsTr("No perfil do Spotify") : p["public"] === false ? qsTr("Fora do perfil do Spotify") : "",
                           detail: qsTr("Spotify") + (total >= 0 ? " · " + root.plural(total, qsTr("1 música"), qsTr("%1 músicas")) : "") + (p.owner ? " · " + qsTr("de %1").arg(p.owner.display_name || p.owner.id) : ""),
                           exportable: mine, reason: mine ? "" : qsTr("O Spotify só entrega as músicas de playlists suas ou colaborativas."),
                           checked: mine && root.preset.indexOf(key) >= 0 })
            }
            root.entries = root.entries.concat(add)
            if (data.next && root.entries.length < 600) root.spotifyPage(data.next, {}, s)
            else root.loadingList = false
        })
    }

    // Faixas de uma playlist no formato de App.exportPlaylists. done(rows, error)
    function personalRows(id) {
        const out = []
        const rows = root.app.music.playlistTracks(id)
        for (let i = 0; i < rows.length; ++i) {
            const t = rows[i]
            out.push({ title: t.title || "", artists: t.artist ? [t.artist] : [], album: t.album || "",
                       releaseDate: t.year ? String(t.year) : "", addedAt: t.addedAt || "", uri: t.uri || t.id || "",
                       provider: t.provider || "", durationMs: t.durationMs !== undefined ? t.durationMs : -1, explicit: !!t.explicit })
        }
        return out
    }
    function spotifyRows(id, s, done) {
        const out = []
        function page(path, query) {
            root.app.api.call("GET", path, query, null, function(status, data) {
                if (s !== root.serial) return
                if (status !== 200 || !data) { done(out, qsTr("HTTP %1").arg(status)); return }
                for (const e of (data.items || [])) {
                    const t = e && (e.item || e.track)
                    if (!t) continue
                    out.push({ title: t.name || "", artists: (t.artists || []).map(a => a.name), album: t.album ? t.album.name : "",
                               releaseDate: t.album ? (t.album.release_date || "") : "", addedAt: e.added_at || "", uri: t.uri || "",
                               provider: "Spotify", durationMs: t.duration_ms !== undefined ? t.duration_ms : -1, explicit: !!t.explicit })
                }
                root.status = qsTr("Lendo playlists do Spotify… %1 músicas").arg(out.length)
                if (data.next && out.length < 20000) page(data.next, {})
                else done(out, "")
            })
        }
        page("/playlists/" + id + "/items", { limit: 50 })
    }

    function start(folder) {
        const s = ++serial
        working = true
        const chosen = entries.filter(e => e.checked)
        const ready = [], failed = []
        let index = 0
        function next() {
            if (s !== root.serial) return
            if (index >= chosen.length) { finish(ready, failed, folder); return }
            const e = chosen[index++]
            root.status = qsTr("Preparando %1 de %2: %3").arg(index).arg(chosen.length).arg(e.name)
            const base = { name: e.name, description: e.description, owner: e.owner, uri: e.uri, visibility: e.visibility,
                           source: e.source === "spotify" ? "Spotify" : qsTr("Biblioteca pessoal"), complete: true }
            if (e.source === "personal") { ready.push(Object.assign(base, { tracks: personalRows(e.id) })); Qt.callLater(next); return }
            spotifyRows(e.id, s, function(rows, error) {
                if (error) failed.push(qsTr("%1 (%2)").arg(e.name).arg(error))
                else ready.push(Object.assign(base, { tracks: rows }))
                next()
            })
        }
        next()
    }
    function finish(ready, failed, folder) {
        working = false
        if (!ready.length) { status = qsTr("Nada exportado. ") + (failed.length ? qsTr("Falharam: %1").arg(failed.join("; ")) : ""); return }
        const result = root.app.exportPlaylists(ready, folder, csvFormat.checked, semicolon.checked)
        const written = result.written || []
        const errors = failed.concat((result.failed || []).map(f => (f.name || "") + " (" + f.reason + ")"))
        lastFolder = written.length ? folder : ""
        status = plural(written.length, qsTr("1 arquivo salvo"), qsTr("%1 arquivos salvos")) + " · " +
                 plural(result.tracks || 0, qsTr("1 música"), qsTr("%1 músicas")) +
                 (errors.length ? "\n" + qsTr("Não exportadas: %1").arg(errors.join("; ")) : "")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#b5c9d6"
            text: qsTr("Escolha as playlists e o formato. TXT tem uma linha \"Artista - Música\" por faixa e pode ser colado de volta no Text to Tonalify. CSV traz todas as colunas (álbum, lançamento, duração, data de inclusão, link) para planilhas.")
        }
        RowLayout {
            RadioButton { id: textFormat; text: qsTr("TXT (lista simples)"); checked: true }
            RadioButton { id: csvFormat; objectName: "exportCsv"; text: qsTr("CSV (completo)") }
            CheckBox { id: semicolon; visible: csvFormat.checked; checked: true; text: qsTr("Ponto e vírgula (Excel em português)") }
        }
        RowLayout {
            Button { text: qsTr("Marcar todas"); enabled: !root.working; onClicked: root.setAll(true) }
            Button { text: qsTr("Desmarcar"); enabled: !root.working; onClicked: root.setAll(false) }
            Label { Layout.fillWidth: true; color: "#a8b0b7"; text: root.loadingList ? qsTr("Carregando playlists da conta…") : root.spotifyStatus; elide: Text.ElideRight }
        }
        ListView {
            id: list
            objectName: "exportPlaylistList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; spacing: 4; model: root.entries
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property var modelData
                width: list.width; height: 56; radius: 8; color: "#20262c"; opacity: modelData.exportable ? 1 : 0.6
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8
                    CheckBox { checked: modelData.checked; enabled: modelData.exportable && !root.working; onToggled: root.setChecked(modelData.key, checked) }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label { text: modelData.name; textFormat: Text.PlainText; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
                        Label { text: modelData.exportable ? modelData.detail : modelData.reason; textFormat: Text.PlainText; color: "#a8b0b7"; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                }
            }
            Label { anchors.centerIn: parent; visible: list.count === 0 && !root.loadingList; text: qsTr("Nenhuma playlist salva ainda."); color: "#a8b0b7" }
        }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.status; visible: text.length > 0; objectName: "exportStatus" }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button { text: qsTr("Abrir pasta"); visible: root.lastFolder.toString().length > 0; onClicked: root.app.openFolder(root.lastFolder) }
            Button { text: qsTr("Fechar"); onClicked: root.close() }
            Button {
                objectName: "exportStart"
                text: root.working ? qsTr("Exportando…") : (root.checkedCount === 1 ? qsTr("Exportar 1 playlist…") : qsTr("Exportar %1 playlists…").arg(root.checkedCount))
                enabled: root.checkedCount > 0 && !root.working && !root.loadingList
                highlighted: true
                onClicked: folderDialog.open()
            }
        }
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Escolha a pasta para salvar os arquivos")
        onAccepted: root.start(selectedFolder)
    }
}
