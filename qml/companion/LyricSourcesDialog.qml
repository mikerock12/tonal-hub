import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Fontes das letras e das traduções (menu principal). 0.25.0: só fontes gratuitas, sem chave, sem
// conta e sem configuração. A busca percorre as fontes ligadas nesta ordem e para na primeira letra
// que confere com a música. "Testar fontes" consulta cada uma de verdade para a música atual.
Dialog {
    id: dlg
    property var companionController: null
    modal: true
    title: "Fontes das letras e das traduções"
    width: Math.min(580, parent ? parent.width - 32 : 580)
    height: Math.min(740, parent ? parent.height - 32 : 700)
    anchors.centerIn: parent
    padding: 18

    readonly property var providers: companionController && companionController.lyricProviders ? companionController.lyricProviders : ({})
    readonly property var registry: {
        companionController && companionController.lyricProviders // reavalia ao ligar/desligar
        return companionController && typeof companionController.lyricSourceRegistry === "function" ? companionController.lyricSourceRegistry() : []
    }
    readonly property var lyricSources: registry.filter(p => p.implemented)
    readonly property var externalSources: registry.filter(p => !p.implemented)
    readonly property var translationProviders: (companionController && companionController.translationProviders ? companionController.translationProviders : [])
        .filter(p => p.implemented && p.id !== "user_import")
    readonly property var testResults: companionController && companionController.sourceTestResults ? companionController.sourceTestResults : []
    readonly property bool testing: !!(companionController && companionController.sourceTesting)
    readonly property var links: {
        companionController && companionController.current
        return companionController && typeof companionController.referenceLinks === "function" ? companionController.referenceLinks() : []
    }
    readonly property int enabledCount: {
        let n = 0
        for (const p of lyricSources) if (providers[p.key] !== false) n++
        return n
    }

    function testOf(id) {
        for (const r of testResults) if (r.id === id) return r
        return null
    }
    // Estado real: o último teste manda; sem teste, só ligada/desligada.
    function statusText(id, on) {
        if (!on) return "Desligada"
        const r = testOf(id)
        if (!r) return dlg.testing ? "Testando…" : "Ligada"
        const secs = (r.ms / 1000).toFixed(1).replace(".", ",") + " s"
        switch (r.status) {
        case "found": return (r.role === "translation" ? "Respondeu" : "Encontrou a letra") + " • " + secs
        case "not_found": return "Sem esta letra • " + secs
        case "rate_limited": return r.id === "mymemory" ? "Cota do dia esgotada" : "Limite de uso agora"
        case "off": return "Desligada"
        }
        return "Sem resposta • " + secs
    }
    function statusColor(id, on) {
        const r = testOf(id)
        if (!on) return "#7f93a3"
        if (!r) return "#8dd3e8"
        return r.status === "found" ? "#8de8b0" : r.status === "not_found" ? "#c7d5e0" : "#ffcf8a"
    }

    background: Rectangle { color: "#111a24"; radius: 16; border.width: 1; border.color: "#2b4254" }
    header: Label { text: dlg.title; color: "#eef3f7"; font.pixelSize: 20; font.bold: true; leftPadding: 18; topPadding: 16; bottomPadding: 4 }
    footer: RowLayout {
        spacing: 8
        Button {
            objectName: "testLyricSources"
            text: dlg.testing ? "Testando fontes…" : "Testar fontes"
            enabled: !dlg.testing && !!dlg.companionController
            Layout.leftMargin: 18; Layout.bottomMargin: 14
            onClicked: dlg.companionController.testSources()
        }
        Button {
            objectName: "importLyricsFile"
            text: "Importar letra/tradução"
            Layout.bottomMargin: 14
            onClicked: importMenu.open()
            Menu {
                id: importMenu
                y: -implicitHeight
                MenuItem { text: "Importar letra (TXT, LRC ou SRT)"; onTriggered: { importPicker.translation = false; importPicker.open() } }
                MenuItem { text: "Importar tradução (TXT, LRC ou SRT)"; onTriggered: { importPicker.translation = true; importPicker.open() } }
            }
        }
        Item { Layout.fillWidth: true }
        Button { objectName: "closeLyricSources"; text: "Fechar"; Layout.rightMargin: 18; Layout.bottomMargin: 14; onClicked: dlg.close() }
    }
    FileDialog {
        id: importPicker
        property bool translation: false
        title: translation ? "Importar tradução" : "Importar letra"
        nameFilters: ["Letras (*.lrc *.txt *.srt)", "Todos os arquivos (*)"]
        onAccepted: if (dlg.companionController) dlg.companionController.importLyricsFile(selectedFile, translation)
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

    component SourceRow: Switch {
        id: sw
        property string sourceId: ""
        property string name: ""
        property string hint: ""
        property bool warn: false
        signal toggledTo(bool on)
        Layout.fillWidth: true
        onToggled: toggledTo(checked)
        indicator: SwitchTrack { on: sw.checked; x: sw.leftPadding; y: (sw.height - height) / 2 }
        contentItem: ColumnLayout {
            spacing: 2
            RowLayout {
                Layout.leftMargin: sw.indicator.width + 10
                Layout.fillWidth: true
                Label { text: sw.name; color: "#eef3f7"; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                Label {
                    objectName: "sourceStatus_" + sw.sourceId
                    text: dlg.statusText(sw.sourceId, sw.checked)
                    color: dlg.statusColor(sw.sourceId, sw.checked)
                    font.pixelSize: 11
                }
            }
            Label {
                Layout.leftMargin: sw.indicator.width + 10
                Layout.fillWidth: true
                text: sw.hint; visible: text.length > 0
                color: sw.warn ? "#ffcf8a" : "#9fb2c2"; font.pixelSize: 11; wrapMode: Text.WordWrap
            }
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
                text: "Todas as fontes são gratuitas e funcionam sem chave, conta ou configuração. A busca tenta as fontes ligadas de cima para baixo e só aceita a letra quando artista, título, versão e duração conferem. As fontes da internet recebem apenas título, artista, álbum e duração."
            }
            Label {
                objectName: "lyricSourcesCount"
                Layout.fillWidth: true; color: dlg.enabledCount === 0 ? "#ff9b8a" : "#8dd3e8"; font.pixelSize: 12
                text: dlg.enabledCount === 0 ? "Nenhuma fonte ligada: as letras só aparecem se você importar manualmente."
                                             : dlg.enabledCount + " de " + dlg.lyricSources.length + " fontes ligadas"
            }
            Label {
                objectName: "sourceTestTarget"
                visible: dlg.testing || dlg.testResults.length > 0
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#8dd3e8"; font.pixelSize: 11
                text: {
                    const c = dlg.companionController && dlg.companionController.current ? dlg.companionController.current : ({})
                    return "Teste com " + (c.title ? "“" + c.title + "” – " + (c.artist || "") : "uma faixa de referência (nenhuma música carregada)")
                }
            }
            Repeater {
                model: dlg.lyricSources
                delegate: SourceRow {
                    required property var modelData
                    required property int index
                    objectName: "lyricSource_" + modelData.key
                    sourceId: modelData.id
                    name: (index + 1) + ". " + modelData.label
                    hint: modelData.note + (modelData.unofficial ? " Fonte sem API oficial." : "")
                    warn: !!modelData.unofficial
                    checked: dlg.providers[modelData.key] !== false
                    onToggledTo: on => { if (dlg.companionController) dlg.companionController.setLyricProvider(modelData.key, on) }
                }
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 11
                text: "A mudança vale na próxima busca. Para buscar de novo a letra da música atual, use Atualizar letra na página da letra."
            }

            Label { text: "Traduções para português"; color: "#eef3f7"; font.pixelSize: 17; font.bold: true; Layout.topMargin: 14 }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
                text: "Ordem automática: tradução importada por você → MyMemory, até acabar a cota gratuita do dia → Google Tradutor. Quando a cota do MyMemory acaba, o app troca sozinho para o Google e avisa no painel da letra. Os versos vão em blocos, sem tempos; nada é inventado: verso sem resposta fica marcado como lacuna."
            }
            Repeater {
                model: dlg.translationProviders
                delegate: SourceRow {
                    required property var modelData
                    objectName: "translationEnabled_" + modelData.id
                    sourceId: modelData.id
                    name: modelData.label
                    hint: (modelData.quotaText ? modelData.quotaText + ". " : "") + modelData.note
                    warn: !!modelData.unofficial
                    checked: !!modelData.enabled
                    onToggledTo: on => { if (dlg.companionController) dlg.companionController.setTranslationProvider(modelData.id, on) }
                }
            }

            Label { text: "Buscar em outras fontes"; color: "#eef3f7"; font.pixelSize: 17; font.bold: true; Layout.topMargin: 14 }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
                text: "Sites que não permitem leitura automática. O Tonal não copia letras deles: os links abrem a pesquisa no navegador e você pode importar a letra como arquivo."
                    + (dlg.externalSources.length ? " (" + dlg.externalSources.map(p => p.label).join(", ") + ")" : "")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: dlg.links
                    delegate: Button {
                        required property var modelData
                        objectName: "referenceLink_" + modelData.id
                        text: modelData.label
                        font.pixelSize: 12
                        onClicked: Qt.openUrlExternally(modelData.url)
                    }
                }
            }
            Label {
                visible: dlg.links.length === 0
                Layout.fillWidth: true; color: "#7f93a3"; font.pixelSize: 11
                text: "Toque uma música para ver os links de pesquisa."
            }
        }
    }
}
