import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// TH-FX-002 + Fontes alternativas de letras: diálogo de configuração Living Sound 3D.
Dialog {
    id: dlg
    property var livingController: typeof livingScene !== "undefined" ? livingScene : null
    property var companionController: null
    modal: true
    title: "Living Sound 3D & Fontes de letras"
    width: Math.min(540, parent ? parent.width - 32 : 520)
    height: Math.min(640, parent ? parent.height - 32 : 600)
    anchors.centerIn: parent
    standardButtons: Dialog.Close

    readonly property var cfg: livingController ? livingController.settings : ({})
    readonly property var qual: livingController ? livingController.quality : ({})
    readonly property var providers: companionController && companionController.lyricProviders ? companionController.lyricProviders : ({})

    background: Rectangle {
        color: "#111a24"
        radius: 16
        border.width: 1
        border.color: "#2b4254"
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        ColumnLayout {
            width: dlg.availableWidth
            spacing: 12

            Label {
                text: "Qualidade gráfica Living 3D (todos os temas e letras)"
                color: "#fff4e2"
                font.pixelSize: 16
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#8dd3e8"
                font.pixelSize: 12
                text: {
                    const req = qual.requested || "auto"
                    const eff = qual.effective || "balanced"
                    const fps = qual.targetFps || 0
                    const reason = qual.degradeReason || ""
                    return "Perfil solicitado: " + req + " · Efetivo: " + eff + (fps > 0 ? " (" + fps + " fps)" : " (estático)")
                        + (reason.length > 0 ? "\nMotivo: " + reason : "")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label { text: "Perfil:"; color: "#d4dde6"; font.pixelSize: 13 }
                ComboBox {
                    id: profileBox
                    Layout.fillWidth: true
                    model: [
                        { id: "auto", label: "Automática (recomendada)" },
                        { id: "ultra", label: "Ultra 3D (Cinema · 60 fps)" },
                        { id: "high", label: "Alta (45–60 fps)" },
                        { id: "balanced", label: "Equilibrada (30 fps)" },
                        { id: "eco", label: "Econômica (20 fps)" },
                        { id: "static", label: "Estática (arte HD fixa)" }
                    ]
                    textRole: "label"
                    currentIndex: {
                        const cur = cfg.profile || "auto"
                        for (let i = 0; i < model.length; ++i) if (model[i].id === cur) return i
                        return 0
                    }
                    onActivated: (idx) => { if (livingController) livingController.setSetting("profile", model[idx].id) }
                }
                Button {
                    text: "Testar"
                    onClicked: { if (livingController) livingController.retryQuality() }
                }
            }

            CheckBox {
                text: "Pausar animações decorativas (mantém capa, busca e letras)"
                checked: !!cfg.decorativePaused
                onToggled: if (livingController) livingController.setSetting("decorativePaused", checked)
            }
            CheckBox {
                text: "Reduzir movimento"
                checked: !!cfg.reduceMotion
                onToggled: if (livingController) livingController.setSetting("reduceMotion", checked)
            }
            CheckBox {
                text: "Partículas 3D em todos os temas e cenários das letras"
                checked: cfg.particlesEnabled !== false
                onToggled: if (livingController) livingController.setSetting("particlesEnabled", checked)
            }
            CheckBox {
                text: "Interação com vento ao mover o cursor/toque"
                checked: cfg.touchInteraction !== false
                onToggled: if (livingController) livingController.setSetting("touchInteraction", checked)
            }
            CheckBox {
                text: "Luzes reativas à música (com fallback ambiente honesto)"
                checked: cfg.musicReactiveLights !== false
                onToggled: if (livingController) livingController.setSetting("musicReactiveLights", checked)
            }
            CheckBox {
                text: "Papai Noel no tema Natal (escala ajustável + reação musical)"
                checked: cfg.santaEnabled !== false
                onToggled: if (livingController) livingController.setSetting("santaEnabled", checked)
            }

            RowLayout {
                Layout.fillWidth: true
                Label { text: "Densidade: " + Math.round((cfg.particleDensity ?? 1) * 100) + "%"; color: "#d4dde6"; font.pixelSize: 12; Layout.preferredWidth: 140 }
                Slider {
                    Layout.fillWidth: true; from: 0; to: 100; stepSize: 5
                    value: Math.round((cfg.particleDensity ?? 1) * 100)
                    onMoved: if (livingController) livingController.setSetting("particleDensity", value / 100)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Noel na capa: " + Math.round((cfg.santaScale ?? 0.28) * 100) + "%"; color: "#d4dde6"; font.pixelSize: 12; Layout.preferredWidth: 140 }
                Slider {
                    Layout.fillWidth: true; from: 20; to: 46; stepSize: 1
                    value: Math.round((cfg.santaScale ?? 0.28) * 100)
                    onMoved: if (livingController) livingController.setSetting("santaScale", value / 100)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Offset Bluetooth: " + ((cfg.visualOffsetMs ?? 0) >= 0 ? "+" : "") + (cfg.visualOffsetMs ?? 0) + " ms"; color: "#d4dde6"; font.pixelSize: 12; Layout.preferredWidth: 140 }
                Slider {
                    Layout.fillWidth: true; from: -500; to: 500; stepSize: 10
                    value: cfg.visualOffsetMs ?? 0
                    onMoved: if (livingController) livingController.setSetting("visualOffsetMs", Math.round(value))
                }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: "#263a4a" }

            Label {
                text: "Fontes alternativas de letras (além do LRCLIB)"
                color: "#fff4e2"
                font.pixelSize: 16
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#a7b8c6"
                font.pixelSize: 11
                text: "Privacidade: quando o LRCLIB não encontra a letra, as fontes alternativas ativadas recebem apenas título, artista e duração via HTTPS. Você pode desligar qualquer fonte."
            }
            CheckBox {
                text: "Arquivo local (.lrc / .txt ao lado da música e tags embutidas)"
                checked: providers.localSidecar !== false
                onToggled: if (companionController) companionController.setLyricProvider("localSidecar", checked)
            }
            CheckBox {
                text: "LRCLIB (fonte principal aberta)"
                checked: providers.lrclib !== false
                onToggled: if (companionController) companionController.setLyricProvider("lrclib", checked)
            }
            CheckBox {
                text: "NetEase (alternativa 1 · letra sincronizada)"
                checked: providers.netease !== false
                onToggled: if (companionController) companionController.setLyricProvider("netease", checked)
            }
            CheckBox {
                text: "KuGou (alternativa 2 · letra sincronizada)"
                checked: providers.kugou !== false
                onToggled: if (companionController) companionController.setLyricProvider("kugou", checked)
            }
            CheckBox {
                text: "QQ Music (alternativa 3 · letra sincronizada)"
                checked: providers.qqmusic !== false
                onToggled: if (companionController) companionController.setLyricProvider("qqmusic", checked)
            }
            CheckBox {
                text: "Migu (alternativa 4 · letra sincronizada)"
                checked: providers.migu !== false
                onToggled: if (companionController) companionController.setLyricProvider("migu", checked)
            }
            CheckBox {
                text: "lyrics.ovh (alternativa 5 · texto simples)"
                checked: providers.lyricsovh !== false
                onToggled: if (companionController) companionController.setLyricProvider("lyricsovh", checked)
            }
        }
    }
}
