import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "LyricView.js" as LyricView

// Seletor dos três modos da letra (0.24.0): Original, Original + tradução e Só tradução.
// Fica no cabeçalho do painel de letra existente (Tonalify, IndieTonal, tela cheia). Trocar o modo
// só muda a exibição: não pausa, não reinicia a faixa nem refaz a busca. A escolha é salva e vale
// para os três apps e para as próximas músicas.
ColumnLayout {
    id: selector
    required property var controller
    property color ink: "#eef6ff"
    property color muted: "#a3b8c8"
    property color accent: "#35a7ff"
    property bool showSource: true
    property bool sourcesExpanded: false
    readonly property string mode: controller.lyricViewMode || "original"
    readonly property var modes: [
        {id: "original", label: "Original", object: "lyricModeOriginal"},
        {id: "bilingual", label: "Original + tradução", object: "lyricModeBilingual"},
        {id: "translation_only", label: "Só tradução", object: "lyricModeTranslation"}
    ]
    signal modeChosen(string mode)
    spacing: 4

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Rectangle {
            objectName: "lyricModeSelector"
            radius: height / 2
            color: Qt.rgba(1, 1, 1, .08)
            border.color: Qt.rgba(1, 1, 1, .18)
            implicitHeight: 30
            implicitWidth: segments.implicitWidth + 6
            Layout.maximumWidth: selector.width
            clip: true
            Row {
                id: segments
                anchors.centerIn: parent
                spacing: 2
                Repeater {
                    model: selector.modes
                    delegate: Rectangle {
                        required property var modelData
                        objectName: modelData.object
                        readonly property bool active: selector.mode === modelData.id
                        height: 26
                        width: caption.implicitWidth + 20
                        radius: 13
                        color: active ? selector.accent : (pick.containsMouse ? Qt.rgba(1, 1, 1, .10) : "transparent")
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.label
                        Accessible.checked: active
                        Text {
                            id: caption
                            anchors.centerIn: parent
                            text: modelData.label
                            color: parent.active ? "#06121c" : selector.ink
                            font.pixelSize: 12
                            font.bold: parent.active
                        }
                        MouseArea {
                            id: pick
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                selector.controller.lyricViewMode = modelData.id
                                selector.modeChosen(modelData.id)
                            }
                        }
                    }
                }
            }
        }
        ComboBox {
            id: sourcePick
            objectName: "translationSourcePicker"
            visible: selector.mode !== "original"
            Layout.preferredWidth: 220
            font.pixelSize: 12
            textRole: "label"
            valueRole: "id"
            // Só serviços implementados e ligados (nenhum pede chave).
            model: {
                let rows = [{id: "", label: "Automática (MyMemory → Google)"}]
                const list = selector.controller.translationProviders || []
                for (const p of list)
                    if (p.implemented && p.id !== "user_import" && p.activation === "enabled")
                        rows.push({id: p.id, label: p.label})
                return rows
            }
            currentIndex: Math.max(0, indexOfValue(selector.controller.manualTranslationProvider || ""))
            onActivated: {
                selector.controller.manualTranslationProvider = currentValue
                selector.controller.translateWith(currentValue)
            }
        }
        Button {
            id: sourcesToggle
            objectName: "lyricSourcesToggle"
            visible: selector.showSource
            text: selector.sourcesExpanded ? qsTr("Ocultar fontes") : qsTr("Fontes e privacidade")
            font.pixelSize: 11
            flat: true
            Accessible.name: selector.sourcesExpanded ? qsTr("Ocultar fontes e privacidade") : qsTr("Mostrar fontes e privacidade")
            onClicked: selector.sourcesExpanded = !selector.sourcesExpanded
        }
    }
    Label {
        objectName: "translationSourceLabel"
        visible: selector.showSource && selector.sourcesExpanded && text.length > 0
        Layout.fillWidth: true
        text: LyricView.sourceText(selector.controller.translationInfo, selector.controller.lyricSource)
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: selector.muted
        font.pixelSize: 11
    }
    // Crédito exigido pelo Unison: link da letra e de quem a enviou.
    Label {
        objectName: "lyricSourceCredit"
        readonly property var info: selector.controller.lyricSourceInfo || ({})
        visible: selector.showSource && selector.sourcesExpanded && !!info.sourceUrl
        Layout.fillWidth: true
        textFormat: Text.StyledText
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: selector.muted
        linkColor: selector.accent
        function esc(t) { return String(t || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
        text: "<a href=\"" + esc(info.sourceUrl) + "\">Ver no Unison</a>"
              + (info.contributor ? " · enviada por " + (info.contributorUrl ? "<a href=\"" + esc(info.contributorUrl) + "\">" + esc(info.contributor) + "</a>" : esc(info.contributor)) : "")
        onLinkActivated: link => Qt.openUrlExternally(link)
        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }
}
