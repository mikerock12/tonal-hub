import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Escolher fontes das letras das músicas (menu principal). A busca percorre as
// fontes ligadas nesta ordem e para na primeira que encontrar a letra.
Dialog {
    id: dlg
    property var companionController: null
    modal: true
    title: "Fontes das letras e das traduções"
    width: Math.min(560, parent ? parent.width - 32 : 560)
    height: Math.min(720, parent ? parent.height - 32 : 680)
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
    readonly property var translationProviders: companionController && companionController.translationProviders ? companionController.translationProviders : []
    readonly property var pendingSources: {
        const all = companionController && typeof companionController.lyricSourceRegistry === "function" ? companionController.lyricSourceRegistry() : []
        return all.filter(p => !p.implemented)
    }
    function activationText(p) {
        switch (p.activation) {
        case "enabled": return "Ativa"
        case "disabled": return "Desligada"
        case "not_configured": return p.needsCredential ? "Precisa de chave" : "Não configurada"
        case "pending_license": return "Depende de licença"
        case "degraded": return "Pausada após falhas"
        }
        return ""
    }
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
                text: "A mudança vale na próxima busca. Para buscar de novo a letra da música atual, use Atualizar letra na página da letra. Desde a 0.24.0 o LRCLIB confere artista (inclusive grafia japonesa, coreana e chinesa), título, versão e duração antes de aceitar a letra."
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#ffcf8a"; font.pixelSize: 11
                text: "NetEase, KuGou, QQ Music, Migu e lyrics.ovh não têm API pública oficial de letras: continuam disponíveis como nas versões anteriores, ficam só na memória e podem ser desligadas aqui."
            }

            // ---------------------------------------------------------------- 0.24.0: traduções
            Label { text: "Traduções para português"; color: "#eef3f7"; font.pixelSize: 17; font.bold: true; Layout.topMargin: 14 }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
                text: "Ordem automática: IA contextual (OpenAI, Anthropic, Gemini) → DeepL → Google Cloud → Google Tradutor (web). Fontes pagas só funcionam com a sua própria chave e são cobradas na sua conta do serviço. As chaves ficam no Gerenciador de Credenciais do Windows e nunca aparecem de novo nesta tela."
            }
            Repeater {
                model: dlg.translationProviders
                delegate: Rectangle {
                    id: card
                    required property var modelData
                    objectName: "translationProvider_" + modelData.id
                    visible: modelData.implemented && modelData.id !== "user_import"
                    Layout.fillWidth: true
                    implicitHeight: visible ? cardColumn.implicitHeight + 20 : 0
                    radius: 10; color: "#16222e"; border.width: 1; border.color: "#2b4254"
                    ColumnLayout {
                        id: cardColumn
                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 10
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Switch {
                                id: on
                                objectName: "translationEnabled_" + card.modelData.id
                                checked: card.modelData.enabled
                                indicator: SwitchTrack { on: on.checked; x: on.leftPadding; y: (on.height - height) / 2 }
                                onToggled: dlg.companionController.setTranslationProvider(card.modelData.id, checked, card.modelData.model || "")
                            }
                            Label { text: card.modelData.label; color: "#eef3f7"; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                            Label {
                                objectName: "translationActivation_" + card.modelData.id
                                text: dlg.activationText(card.modelData)
                                color: card.modelData.activation === "enabled" ? "#8de8b0" : card.modelData.activation === "degraded" ? "#ffcf8a" : "#9fb2c2"
                                font.pixelSize: 11
                            }
                        }
                        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 11; text: card.modelData.note; visible: text.length > 0 }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: !!card.modelData.needsCredential
                            TextField {
                                id: keyField
                                objectName: "translationKey_" + card.modelData.id
                                Layout.fillWidth: true
                                echoMode: TextInput.Password
                                placeholderText: card.modelData.hasKey ? "Chave guardada • digite outra para trocar" : "Cole a sua chave de API"
                                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                            }
                            Button {
                                objectName: "translationSave_" + card.modelData.id
                                text: "Salvar"; enabled: keyField.text.trim().length > 0
                                onClicked: { dlg.companionController.setTranslationKey(card.modelData.id, keyField.text.trim()); keyField.clear() }
                            }
                            Button {
                                text: "Remover"; visible: card.modelData.hasKey
                                onClicked: dlg.companionController.clearTranslationKey(card.modelData.id)
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: !!card.modelData.needsModel
                            Label { text: "Modelo"; color: "#9fb2c2"; font.pixelSize: 12 }
                            TextField {
                                objectName: "translationModel_" + card.modelData.id
                                Layout.fillWidth: true
                                text: card.modelData.model || ""
                                placeholderText: "Nome exato do modelo no serviço"
                                onEditingFinished: if (text !== (card.modelData.model || "")) dlg.companionController.setTranslationProvider(card.modelData.id, card.modelData.enabled, text)
                            }
                        }
                    }
                }
            }

            Label { text: "Fontes que dependem de contrato"; color: "#eef3f7"; font.pixelSize: 17; font.bold: true; Layout.topMargin: 14 }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
                text: "Registradas, mas desligadas até existir licença ou acordo com o serviço. O Tonal não copia letras desses sites."
            }
            Repeater {
                model: dlg.pendingSources
                delegate: Label {
                    required property var modelData
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#c7d5e0"; font.pixelSize: 12
                    text: "• " + modelData.label + (modelData.note ? " — " + modelData.note : "")
                }
            }
        }
    }
}
