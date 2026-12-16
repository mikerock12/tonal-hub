import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Configurações gráficas (menu principal). Cada controle tem efeito visível na hora:
// qualidade, o que se mexe ou fica parado e o tamanho da capa e do Papai Noel.
Dialog {
    id: dlg
    property var living: typeof livingScene !== "undefined" ? livingScene : null
    property int musicVolume: 0
    readonly property bool canCelebrate: on && cfg.profile!=="static" && cfg.themeDecorations!==false
                                          && (!living || living.decorationsAnimated!==false)
    readonly property alias testPopup: testPopup
    onClosed: testPopup.close()
    onCanCelebrateChanged: if (!canCelebrate && testPopup.visible) testPopup.close()

    Popup {
        id: testPopup
        parent: Overlay.overlay
        property bool natal: false
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        padding: 0
        z: 1100
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        onAboutToShow: if (typeof livingScene!=="undefined") livingScene.previewActive=true
        onClosed: if (typeof livingScene!=="undefined") livingScene.previewActive=false
        background: Rectangle {
            color: "#071329"
            Image {
                anchors.fill: parent
                source: testPopup.visible ? "qrc:/companion/resources/living/bg_"+(testPopup.natal ? "natal" : "virada")+".webp" : ""
                fillMode: Image.PreserveAspectCrop
                clip: true
            }
        }
        contentItem: Item {
            Virada {
                anchors.fill: parent
                preview: true
                armed: testPopup.visible
                musicVolume: dlg.musicVolume
                christmas: testPopup.natal
                onFinished: testPopup.close()
            }
            PillButton {
                objectName: "endCelebration"
                text: "Encerrar teste"
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                onClicked: testPopup.close()
            }
        }
    }
    modal: true
    title: "Configurações gráficas"
    width: Math.min(520, parent ? parent.width - 32 : 520)
    height: Math.min(660, parent ? parent.height - 32 : 640)
    anchors.centerIn: parent
    padding: 18

    readonly property var cfg: living ? living.settings : ({})
    readonly property var qual: living ? living.quality : ({})
    readonly property bool on: !cfg.decorativePaused && !cfg.reduceMotion
    readonly property color ink: "#eef3f7"
    readonly property color muted: "#9fb2c2"
    readonly property color accent: "#35a7ff"
    readonly property color field: "#1a2733"
    readonly property color line: "#2f4658"

    function set(key, value) { if (living) living.setSetting(key, value) }

    readonly property var profiles: [
        { id: "auto", label: "Automática", hint: "Ajusta sozinha conforme o computador aguenta, sem atrapalhar o áudio." },
        { id: "ultra", label: "Máxima", hint: "60 quadros por segundo, mais partículas e brilho." },
        { id: "balanced", label: "Equilibrada", hint: "30 quadros por segundo e quantidade média de partículas." },
        { id: "eco", label: "Econômica", hint: "20 quadros por segundo, poucas partículas e sem brilho." },
        { id: "static", label: "Parada", hint: "Só a arte de fundo, sem nada se mexendo." }
    ]
    readonly property int profileIndex: {
        const cur = cfg.profile === "high" ? "ultra" : (cfg.profile || "auto")
        for (let i = 0; i < profiles.length; ++i) if (profiles[i].id === cur) return i
        return 0
    }
    readonly property string statusText: {
        if (!on) return "Animações paradas. Capa, letras e controles continuam normais."
        if (!qual.running) return "Agora: tudo parado (arte fixa)."
        const names = { ultra: "Máxima", high: "Alta", balanced: "Equilibrada", eco: "Econômica", static: "Parada" }
        return "Agora: " + (names[qual.effective] || qual.effective) + " · " + qual.targetFps + " quadros/s · "
            + qual.maxParticles + " partículas" + (qual.degradeReason ? "\n" + qual.degradeReason : "")
    }

    background: Rectangle { color: "#111a24"; radius: 16; border.width: 1; border.color: "#2b4254" }
    header: Label {
        text: dlg.title; color: dlg.ink; font.pixelSize: 20; font.bold: true
        leftPadding: 18; topPadding: 16; bottomPadding: 4
    }
    // 0.23.2: rodapé com as mesmas margens do conteúdo e botões em pílula do diálogo.
    footer: Item {
        implicitHeight: 66
        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 18; anchors.rightMargin: 18; height: 1; color: dlg.line }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18; anchors.rightMargin: 18; anchors.topMargin: 12; anchors.bottomMargin: 14
            spacing: 10
            Item { Layout.fillWidth: true }
            PillButton { objectName: "graphicsReset"; text: "Restaurar padrão"; onClicked: if (dlg.living) dlg.living.resetDefaults() }
            PillButton { objectName: "graphicsClose"; text: "Fechar"; primary: true; onClicked: dlg.close() }
        }
    }

    component PillButton: Button {
        id: pill
        property bool primary: false
        property bool selected: false
        readonly property bool lit: primary || selected
        implicitHeight: 36
        implicitWidth: Math.max(96, label.implicitWidth + 32)
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        contentItem: Label {
            id: label
            text: pill.text
            color: pill.lit ? "#07131d" : dlg.ink
            font.pixelSize: 13
            font.bold: pill.lit
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: height / 2
            color: pill.lit ? (pill.down ? Qt.darker(dlg.accent, 1.15) : pill.hovered ? Qt.lighter(dlg.accent, 1.08) : dlg.accent)
                            : (pill.down ? "#25384a" : pill.hovered ? "#21323f" : dlg.field)
            border.width: pill.visualFocus ? 2 : 1
            border.color: pill.visualFocus ? "#ffffff" : (pill.lit ? dlg.accent : dlg.line)
            Behavior on color { ColorAnimation { duration: 90 } }
        }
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
    component SectionTitle: ColumnLayout {
        property alias text: title.text
        Layout.fillWidth: true
        Layout.topMargin: 8
        spacing: 6
        Label { id: title; color: dlg.ink; font.pixelSize: 14; font.bold: true }
        Rectangle { Layout.fillWidth: true; height: 1; color: dlg.line }
    }
    // Interruptor à esquerda, alinhado à primeira linha do texto; o texto ocupa a largura restante.
    component Toggle: Switch {
        id: sw
        property string hint: ""
        Layout.fillWidth: true
        enabled: dlg.on
        opacity: enabled ? 1 : 0.45
        leftPadding: 0; rightPadding: 0; topPadding: 4; bottomPadding: 4
        indicator: SwitchTrack { on: sw.checked; x: 0; y: sw.topPadding }
        contentItem: Column {
            leftPadding: 54
            spacing: 2
            Label { text: sw.text; color: dlg.ink; font.pixelSize: 13; width: sw.availableWidth - 54; wrapMode: Text.WordWrap; topPadding: 3 }
            Label { visible: sw.hint.length > 0; text: sw.hint; color: dlg.muted; font.pixelSize: 11; width: sw.availableWidth - 54; wrapMode: Text.WordWrap }
        }
    }
    component SizeRow: RowLayout {
        id: row
        property string label
        property string key
        property real from: 0
        property real to: 100
        property real value: 0
        Layout.fillWidth: true
        spacing: 10
        Label { text: row.label; color: dlg.ink; font.pixelSize: 13; Layout.preferredWidth: 120 + 54 * row.indent; leftPadding: 54 * row.indent }
        property real indent: 0
        Slider {
            id: slider
            objectName: row.key + "Slider"
            Layout.fillWidth: true; from: row.from; to: row.to; stepSize: 1
            value: row.value
            onMoved: dlg.set(row.key, value / 100)
            background: Rectangle {
                x: slider.leftPadding; y: slider.topPadding + slider.availableHeight / 2 - height / 2
                width: slider.availableWidth; height: 6; radius: 3; color: "#26394a"
                Rectangle { width: slider.visualPosition * parent.width; height: parent.height; radius: 3; color: dlg.accent }
            }
            handle: Rectangle {
                x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                y: slider.topPadding + slider.availableHeight / 2 - height / 2
                width: 20; height: 20; radius: 10
                color: slider.pressed ? "#dceeff" : "#ffffff"
                border.width: 3; border.color: dlg.accent
            }
        }
        Rectangle {
            Layout.preferredWidth: 52; Layout.preferredHeight: 26; radius: 13
            color: dlg.field; border.width: 1; border.color: dlg.line
            Label { anchors.centerIn: parent; text: Math.round(row.value) + "%"; color: dlg.ink; font.pixelSize: 12; font.features: ({ "tnum": 1 }) }
        }
    }

    ScrollView {
        id: scroller
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            // Reserva a faixa da barra de rolagem: nada encosta nem passa por baixo dela.
            width: scroller.availableWidth - 14
            spacing: 10

            Switch {
                id: master
                objectName: "graphicsMaster"
                Layout.fillWidth: true
                checked: dlg.on
                text: "Animações ligadas"
                font.pixelSize: 15
                onToggled: { dlg.set("reduceMotion", false); dlg.set("decorativePaused", !checked) }
                leftPadding: 0; rightPadding: 0
                indicator: SwitchTrack { on: master.checked; x: 0; y: (master.height - height) / 2 }
                contentItem: Label { leftPadding: 54; text: master.text; color: dlg.ink; font.pixelSize: 15; font.bold: true; verticalAlignment: Text.AlignVCenter }
            }
            Label { objectName: "graphicsStatus"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#8dd3e8"; font.pixelSize: 12; text: dlg.statusText }

            SectionTitle { text: "Festas" }
            GridLayout {
                Layout.fillWidth: true
                columns: width<315 ? 1 : 2
                columnSpacing: 10
                PillButton {
                    objectName: "testNewYear"
                    Layout.fillWidth: true
                    text: "teste da virada"
                    enabled: dlg.canCelebrate
                    onClicked: { testPopup.natal=false; testPopup.open() }
                }
                PillButton {
                    objectName: "testChristmas"
                    Layout.fillWidth: true
                    text: "teste do Natal"
                    enabled: dlg.canCelebrate
                    onClicked: { testPopup.natal=true; testPopup.open() }
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: dlg.muted
                font.pixelSize: 12
                text: dlg.canCelebrate ? "Prévia de 25 segundos em qualquer tema. Para ouvir os efeitos, toque uma música neste aparelho."
                                       : "Ative as animações e as decorações e escolha uma qualidade diferente de Parada."
            }

            SectionTitle { text: "Qualidade" }
            // Cinco pílulas de mesma largura quando cabem; em janelas estreitas, três por linha.
            GridLayout {
                id: profileGrid
                objectName: "graphicsProfiles"
                Layout.fillWidth: true
                columns: width >= 440 ? 5 : 3
                columnSpacing: 6; rowSpacing: 6
                enabled: dlg.on
                opacity: enabled ? 1 : 0.45
                Repeater {
                    model: dlg.profiles
                    delegate: PillButton {
                        required property var modelData
                        required property int index
                        objectName: "profile_" + modelData.id
                        text: modelData.label
                        selected: index === dlg.profileIndex
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitWidth: 60
                        onClicked: dlg.set("profile", modelData.id)
                    }
                }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: dlg.muted; font.pixelSize: 11; text: dlg.profiles[dlg.profileIndex].hint }

            SectionTitle { text: "O que se mexe" }
            Toggle {
                objectName: "graphicsParticles"
                text: "Partículas do cenário"
                hint: "Neve, faíscas, brasas e bolhas conforme o tema e o fundo da letra."
                checked: dlg.cfg.particlesEnabled !== false
                onToggled: dlg.set("particlesEnabled", checked)
            }
            SizeRow {
                indent: 1
                label: "Quantidade"
                key: "particleDensity"
                from: 10; to: 100
                value: Math.round((dlg.cfg.particleDensity ?? 1) * 100)
                enabled: dlg.on && dlg.cfg.particlesEnabled !== false
                opacity: enabled ? 1 : 0.45
            }
            Toggle {
                objectName: "graphicsDecorations"
                text: "Decorações do tema"
                hint: "Luzes e guirlanda do Natal, sangue, brasas e teias do Halloween, aros do botão tocar."
                checked: dlg.cfg.themeDecorations !== false
                onToggled: dlg.set("themeDecorations", checked)
            }
            Toggle {
                objectName: "graphicsSanta"
                text: "Papai Noel na capa (tema Natal)"
                hint: "Dança com a música. Clique nele para tocar o sino."
                checked: dlg.cfg.santaEnabled !== false
                onToggled: dlg.set("santaEnabled", checked)
            }
            Toggle {
                objectName: "graphicsReactive"
                text: "Reagir à música"
                hint: "A batida acelera e acende as partículas, as luzes e a dança do Papai Noel."
                checked: dlg.cfg.musicReactiveLights !== false
                onToggled: dlg.set("musicReactive", checked)
            }
            Toggle {
                objectName: "graphicsPointer"
                text: "Reagir ao mouse"
                hint: "Passar o cursor sobre o cenário empurra as partículas como vento."
                checked: dlg.cfg.touchInteraction !== false
                onToggled: dlg.set("touchInteraction", checked)
            }

            SectionTitle { text: "Tamanhos" }
            SizeRow {
                label: "Capa da música"
                key: "coverScale"
                from: 60; to: 100
                value: Math.round((dlg.cfg.coverScale ?? 1) * 100)
            }
            SizeRow {
                label: "Papai Noel"
                key: "santaScale"
                from: 20; to: 46
                value: Math.round((dlg.cfg.santaScale ?? 0.28) * 100)
                enabled: dlg.cfg.santaEnabled !== false
                opacity: enabled ? 1 : 0.45
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: dlg.muted; font.pixelSize: 11
                text: "As mudanças valem na hora, na página da música, no Tocando agora e nas letras. O áudio tem prioridade: se a reprodução engasgar, as animações diminuem sozinhas." }
        }
    }
}
