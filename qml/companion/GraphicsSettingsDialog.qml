import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Configurações gráficas (menu principal). Cada controle tem efeito visível na hora:
// qualidade, o que se mexe ou fica parado e o tamanho da capa e do Papai Noel.
Dialog {
    id: dlg
    property var living: typeof livingScene !== "undefined" ? livingScene : null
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
    footer: RowLayout {
        spacing: 8
        Item { Layout.fillWidth: true }
        Button { objectName: "graphicsReset"; text: "Restaurar padrão"; onClicked: if (dlg.living) dlg.living.resetDefaults() }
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
    component SectionTitle: Label { color: dlg.ink; font.pixelSize: 14; font.bold: true; Layout.topMargin: 6 }
    component Toggle: Switch {
        id: sw
        property string hint: ""
        Layout.fillWidth: true
        enabled: dlg.on
        opacity: enabled ? 1 : 0.45
        indicator: SwitchTrack { on: sw.checked; x: sw.leftPadding; y: (sw.height - height) / 2 }
        contentItem: Column {
            leftPadding: sw.indicator.width + 10
            spacing: 2
            Label { text: sw.text; color: dlg.ink; font.pixelSize: 13; width: parent.width - parent.leftPadding; wrapMode: Text.WordWrap }
            Label { visible: sw.hint.length > 0; text: sw.hint; color: dlg.muted; font.pixelSize: 11; width: parent.width - parent.leftPadding; wrapMode: Text.WordWrap }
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
        Label { text: row.label; color: dlg.ink; font.pixelSize: 13; Layout.preferredWidth: 130 }
        Slider {
            objectName: row.key + "Slider"
            Layout.fillWidth: true; from: row.from; to: row.to; stepSize: 1
            value: row.value
            onMoved: dlg.set(row.key, value / 100)
        }
        Label { text: Math.round(row.value) + "%"; color: dlg.muted; font.pixelSize: 12; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight }
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 10

            Switch {
                id: master
                objectName: "graphicsMaster"
                Layout.fillWidth: true
                checked: dlg.on
                text: "Animações ligadas"
                font.pixelSize: 15
                onToggled: { dlg.set("reduceMotion", false); dlg.set("decorativePaused", !checked) }
                indicator: SwitchTrack { on: master.checked; x: master.leftPadding; y: (master.height - height) / 2 }
                contentItem: Label { leftPadding: master.indicator.width + 10; text: master.text; color: dlg.ink; font.pixelSize: 15; font.bold: true; verticalAlignment: Text.AlignVCenter }
            }
            Label { objectName: "graphicsStatus"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#8dd3e8"; font.pixelSize: 12; text: dlg.statusText }

            SectionTitle { text: "Qualidade" }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                enabled: dlg.on
                opacity: enabled ? 1 : 0.45
                Repeater {
                    model: dlg.profiles
                    delegate: Button {
                        required property var modelData
                        required property int index
                        objectName: "profile_" + modelData.id
                        text: modelData.label
                        checkable: true
                        checked: index === dlg.profileIndex
                        onClicked: dlg.set("profile", modelData.id)
                        contentItem: Label { text: parent.text; color: parent.checked ? "#07131d" : dlg.ink; font.pixelSize: 13; font.bold: parent.checked; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        background: Rectangle { implicitHeight: 34; implicitWidth: 92; radius: 17; color: parent.checked ? dlg.accent : "#1c2a37"; border.width: 1; border.color: parent.checked ? dlg.accent : "#2f4658" }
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
