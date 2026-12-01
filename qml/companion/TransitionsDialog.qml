import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Transições entre as músicas da fila: liga/desliga, efeito fixo ou
// aleatório, quanto do fim da música atual recebe o efeito e quanto do
// começo da próxima entra na mescla (3 a 10 s cada). As escolhas valem para
// toda lista de reprodução tocada pelo Tonalify neste computador.
Dialog {
    id: dialog
    objectName: "transitionsDialog"
    required property var player
    property color accent: "#009bd6"
    property color surface: "#1c1f24"
    property color ink: "#f5f5f5"
    property color muted: "#a5a8ad"
    parent: Overlay.overlay
    modal: true
    title: qsTr("Transições entre músicas")
    width: Math.min(560, parent ? parent.width - 40 : 540)
    height: Math.min(700, parent ? parent.height - 60 : 660)
    anchors.centerIn: parent
    standardButtons: Dialog.Close
    palette.window: surface
    palette.windowText: ink
    palette.text: ink
    palette.buttonText: ink
    palette.base: Qt.darker(surface, 1.5)
    palette.button: Qt.lighter(surface, 1.6)
    palette.mid: muted
    palette.dark: accent
    palette.highlight: accent
    background: Rectangle { color: dialog.surface; radius: 18; border.color: "#33ffffff" }
    header: Label { text: dialog.title; color: dialog.ink; font.pixelSize: 22; font.bold: true; padding: 18 }

    contentItem: ScrollView {
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: dialog.availableWidth
            spacing: 12

            Switch {
                objectName: "transitionsEnabled"
                text: qsTr("Transições ligadas")
                checked: dialog.player.transitionsEnabled
                onToggled: dialog.player.transitionsEnabled = checked
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: dialog.muted
                text: qsTr("Mescla o fim de cada música com o começo da próxima, como um DJ.")
            }
            Switch {
                objectName: "trimSilenceEnabled"
                text: qsTr("Tirar silêncio no final da faixa / começo da próxima")
                checked: dialog.player.trimSilenceEnabled
                onToggled: dialog.player.trimSilenceEnabled = checked
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: dialog.muted
                font.pixelSize: 12
                text: qsTr("Remove somente quadros com os dois canais em zero digital. Funciona sozinha ou junto com as transições; volumes baixos não são cortados.")
            }
            Label {
                Layout.fillWidth: true
                visible: !dialog.player.transitionsAvailable
                wrapMode: Text.Wrap
                color: "#ffb4a8"
                text: qsTr("As transições usam o processamento de áudio do Tonal. Ative-o em Áudio para ouvir os efeitos.")
            }
            Label { text: qsTr("Efeito"); font.bold: true; color: dialog.ink }
            ButtonGroup { id: effects }
            Repeater {
                model: dialog.player.transitionEffects
                delegate: RadioButton {
                    required property var modelData
                    objectName: "transition_" + modelData.id
                    Layout.fillWidth: true
                    text: modelData.name
                    ButtonGroup.group: effects
                    enabled: dialog.player.transitionsEnabled
                    checked: dialog.player.transitionEffect === modelData.id
                    onClicked: dialog.player.transitionEffect = modelData.id
                    contentItem: Column {
                        id: entry
                        readonly property var control: entry.parent
                        leftPadding: control && control.indicator ? control.indicator.width + control.spacing : 28
                        spacing: 2
                        opacity: enabled ? 1 : 0.55
                        Label { text: modelData.name; color: dialog.ink; font.pixelSize: 15; font.bold: modelData.id === "random" }
                        Label { width: dialog.availableWidth - 70; text: modelData.description; color: dialog.muted; font.pixelSize: 12; wrapMode: Text.Wrap }
                    }
                }
            }
            Label { text: qsTr("Fim da música atual com o efeito: %1 s").arg(seconds.value); font.bold: true; color: dialog.ink }
            Slider {
                id: seconds
                objectName: "transitionSeconds"
                Layout.fillWidth: true
                from: 3; to: 10; stepSize: 1; snapMode: Slider.SnapAlways
                enabled: dialog.player.transitionsEnabled
                value: dialog.player.transitionSeconds
                onMoved: dialog.player.transitionSeconds = Math.round(value)
            }
            Label { text: qsTr("Começo da próxima na mescla: %1 s").arg(intro.value); font.bold: true; color: dialog.ink }
            Slider {
                id: intro
                objectName: "transitionIntroSeconds"
                Layout.fillWidth: true
                from: 3; to: 10; stepSize: 1; snapMode: Slider.SnapAlways
                enabled: dialog.player.transitionsEnabled
                value: dialog.player.transitionIntroSeconds
                onMoved: dialog.player.transitionIntroSeconds = Math.round(value)
            }
            Label {
                visible: typeof dialog.player.transitionCurve !== "undefined"
                text: qsTr("Curva de crossfade (TH-AUDIO-011)")
                font.bold: true
                color: dialog.ink
            }
            ComboBox {
                id: curveBox
                objectName: "transitionCurve"
                visible: typeof dialog.player.transitionCurve !== "undefined"
                Layout.fillWidth: true
                enabled: dialog.player.transitionsEnabled
                model: [
                    { id: "equal-power", label: qsTr("Equal-power (padrão · suave)") },
                    { id: "linear", label: qsTr("Linear (direto)") },
                    { id: "adaptive", label: qsTr("Adaptativa por correlação (evita pico em faixas parecidas)") }
                ]
                textRole: "label"
                currentIndex: {
                    const cur = dialog.player.transitionCurve || "equal-power"
                    for (let i = 0; i < model.length; ++i) if (model[i].id === cur) return i
                    return 0
                }
                onActivated: (idx) => { dialog.player.transitionCurve = model[idx].id }
            }
            Label {
                visible: typeof dialog.player.transitionIntensity !== "undefined"
                text: qsTr("Intensidade do efeito: %1%").arg(Math.round(intensitySlider.value))
                font.bold: true
                color: dialog.ink
            }
            Slider {
                id: intensitySlider
                objectName: "transitionIntensity"
                visible: typeof dialog.player.transitionIntensity !== "undefined"
                Layout.fillWidth: true
                from: 0; to: 100; stepSize: 5; snapMode: Slider.SnapAlways
                enabled: dialog.player.transitionsEnabled
                value: Math.round((dialog.player.transitionIntensity !== undefined ? dialog.player.transitionIntensity : 1.0) * 100)
                onMoved: dialog.player.transitionIntensity = value / 100.0
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: dialog.muted
                font.pixelSize: 12
                text: qsTr("A próxima música começa a tocar por baixo da atual pelo tempo escolhido e as duas terminam a mescla juntas, no último instante da atual. O efeito ocupa o fim da música atual. Pular, escolher outra música ou buscar um trecho troca na hora, sem efeito. Não vale para a última música da fila, para a repetição de uma música só nem para arquivos locais.")
            }
            Label {
                Layout.fillWidth: true
                visible: dialog.player.transitionStatus.length > 0
                color: dialog.accent
                text: dialog.player.transitionStatus
            }
        }
    }
}
