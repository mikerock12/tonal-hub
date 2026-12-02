import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Escolher fontes das letras das músicas (menu principal). A busca percorre as
// fontes ligadas nesta ordem e para na primeira que encontrar a letra.
Dialog {
    id: dlg
    property var companionController: null
    modal: true
    title: "Fontes das letras das músicas"
    width: Math.min(500, parent ? parent.width - 32 : 500)
    height: Math.min(600, parent ? parent.height - 32 : 580)
    anchors.centerIn: parent
    padding: 18

    readonly property var providers: companionController && companionController.lyricProviders ? companionController.lyricProviders : ({})
    readonly property var sources: [
        { id: "localSidecar", name: "Arquivo local", hint: "Arquivo .lrc ou .txt ao lado da música e letra gravada no próprio arquivo. Nada sai do computador." },
        { id: "lrclib", name: "LRCLIB", hint: "Fonte principal, aberta, com letras sincronizadas." },
        { id: "netease", name: "NetEase", hint: "Alternativa com letras sincronizadas." },
        { id: "kugou", name: "KuGou", hint: "Alternativa com letras sincronizadas." },
        { id: "qqmusic", name: "QQ Music", hint: "Alternativa com letras sincronizadas." },
        { id: "migu", name: "Migu", hint: "Alternativa com letras sincronizadas." },
        { id: "lyricsovh", name: "lyrics.ovh", hint: "Última tentativa, só texto (sem sincronia)." }
    ]
    readonly property int enabledCount: {
        let n = 0
        for (let i = 0; i < sources.length; ++i) if (providers[sources[i].id] !== false) n++
        return n
    }

    background: Rectangle { color: "#111a24"; radius: 16; border.width: 1; border.color: "#2b4254" }
    header: Label { text: dlg.title; color: "#eef3f7"; font.pixelSize: 20; font.bold: true; leftPadding: 18; topPadding: 16; bottomPadding: 4 }
    footer: RowLayout {
        Item { Layout.fillWidth: true }
        Button { text: "Fechar"; Layout.rightMargin: 18; Layout.bottomMargin: 14; onClicked: dlg.close() }
    }

    component SwitchTrack: Rectangle {
        property bool on: false
        implicitWidth: 44; implicitHeight: 24; radius: 12
        color: on ? "#35a7ff" : "#2a3a48"
        border.width: 1; border.color: on ? "#35a7ff" : "#4a6274"
        Rectangle {
            x: parent.on ? parent.width - width - 3 : 3; y: 3
            width: 18; height: 18; radius: 9; color: "#ffffff"
            Behavior on x { NumberAnimation { duration: 120 } }
        }
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 8
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
                text: "A busca tenta as fontes ligadas de cima para baixo e para na primeira que encontrar. As fontes da internet recebem só título, artista e duração."
            }
            Label {
                objectName: "lyricSourcesCount"
                Layout.fillWidth: true; color: dlg.enabledCount === 0 ? "#ff9b8a" : "#8dd3e8"; font.pixelSize: 12
                text: dlg.enabledCount === 0 ? "Nenhuma fonte ligada: as letras só aparecem se você importar manualmente."
                                             : dlg.enabledCount + " de " + dlg.sources.length + " fontes ligadas"
            }
            Repeater {
                model: dlg.sources
                delegate: Switch {
                    id: sw
                    required property var modelData
                    required property int index
                    objectName: "lyricSource_" + modelData.id
                    Layout.fillWidth: true
                    checked: dlg.providers[modelData.id] !== false
                    onToggled: if (dlg.companionController) dlg.companionController.setLyricProvider(modelData.id, checked)
                    indicator: SwitchTrack { on: sw.checked; x: sw.leftPadding; y: (sw.height - height) / 2 }
                    contentItem: Column {
                        leftPadding: sw.indicator.width + 10
                        spacing: 2
                        Label { text: (sw.index + 1) + ". " + sw.modelData.name; color: "#eef3f7"; font.pixelSize: 14; font.bold: true }
                        Label { text: sw.modelData.hint; color: "#9fb2c2"; font.pixelSize: 11; width: parent.width - parent.leftPadding; wrapMode: Text.WordWrap }
                    }
                }
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 11
                text: "A mudança vale na próxima busca. Para buscar de novo a letra da música atual, use Atualizar letra na página da letra."
            }
        }
    }
}
