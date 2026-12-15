import QtQuick
import QtQuick.Window

// TH-FX-001 / TH-FX-002 / TH-FX-003: Camada visual 3D cinematográfica e
// partículas interativas para TODOS os 9 temas e 19 cenários animados das letras.
// Estritamente visual: não captura cliques, busca, rolagem ou gestos de controles.
Item {
    id: overlay
    property string themeId: "tonal"
    property string lyricMode: ""
    property bool playing: false
    property bool active: true
    property var controller: typeof livingScene !== "undefined" ? livingScene : null
    property real backdropOpacity: lyricMode.length > 0 ? 0.88 : 0.72
    property real scrimOpacity: lyricMode.length > 0 ? 0.42 : 0.36
    property bool showBackdrop: true
    // 3 = fundo + meio (atrás da capa); 4 = só o plano da frente (sobre a capa).
    property int planeMask: 7
    readonly property bool canvasRunning: !!(particleLoader.item && particleLoader.item.nativeItem && particleLoader.item.nativeItem.running)

    readonly property bool isStaticMode: lyricMode === "Sem animação"
        || (controller && controller.settings && (controller.settings.decorativePaused || controller.settings.reduceMotion || controller.settings.particlesEnabled === false || controller.effectiveProfile === "static"))

    function backdropPath() {
        if (lyricMode === "Reflexos de ouro") return "qrc:/companion/resources/living/bg_virada.webp"
        if (lyricMode === "Virada no Guaíba")
            return "qrc:/companion/resources/living/lyrics_virada_scene.webp"
        if (lyricMode === "Natal" || lyricMode === "Neve")
            return "qrc:/companion/resources/living/lyrics_natal_scene.webp"
        if (lyricMode === "Halloween" || lyricMode === "Bruxas" || lyricMode === "Monstros" || lyricMode === "Vampiros")
            return "qrc:/companion/resources/living/bg_halloween.webp"
        if (lyricMode === "Aurora")
            return "qrc:/companion/resources/living/bg_aurora.webp"
        if (lyricMode === "Lareira")
            return "qrc:/companion/resources/living/bg_solar.webp"
        if (lyricMode === "Chuva")
            return "qrc:/companion/resources/living/bg_oceano.webp"
        if (lyricMode === "Grade")
            return "qrc:/companion/resources/living/bg_neon.webp"
        const tid = themeId && themeId.length > 0 ? themeId : "tonal"
        return "qrc:/companion/resources/living/bg_" + tid + ".webp"
    }

    // 1. Camada fotográfica/3D preservada em alta qualidade mesmo no perfil Estático.
    Image {
        id: backdropImg
        anchors.fill: parent
        visible: overlay.showBackdrop && overlay.lyricMode !== "Capa" && overlay.lyricMode !== "Foto"
        source: visible ? overlay.backdropPath() : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        mipmap: true
        opacity: overlay.backdropOpacity
    }

    // Scrim graduado central garantindo contraste WCAG AA do texto e capa.
    Rectangle {
        anchors.fill: parent
        visible: backdropImg.visible
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(0.03, 0.07, 0.12, overlay.scrimOpacity * 0.75) }
            GradientStop { position: 0.45; color: Qt.rgba(0.03, 0.07, 0.12, overlay.scrimOpacity * 1.15) }
            GradientStop { position: 1.0; color: Qt.rgba(0.03, 0.07, 0.12, overlay.scrimOpacity * 0.90) }
        }
    }

    // 2. Motor C++ de partículas em 3 planos de profundidade (carregado dinamicamente
    // para manter compatibilidade total com os testes QML isolados sem o módulo nativo).
    Loader {
        id: particleLoader
        anchors.fill: parent
        active: overlay.visible && overlay.active && !overlay.isStaticMode
        sourceComponent: Component {
            Item {
                id: holder
                anchors.fill: parent
                property var nativeItem: null
                Component.onCompleted: {
                    try {
                        nativeItem = Qt.createQmlObject(
                            'import QtQuick; import TonalLiving 1.0; LivingSceneCanvas { anchors.fill: parent }',
                            holder, "LivingSceneCanvasDynamic")
                        syncProps()
                    } catch (e) {
                        nativeItem = null
                    }
                }
                function syncProps() {
                    if (!nativeItem) return
                    nativeItem.controller = overlay.controller
                    nativeItem.themeId = overlay.themeId
                    nativeItem.lyricMode = overlay.lyricMode
                    nativeItem.active = overlay.active && overlay.visible
                    nativeItem.playing = overlay.playing
                    nativeItem.sourcePermitted = true
                    nativeItem.planeMask = overlay.planeMask
                }
                Connections {
                    target: overlay
                    function onThemeIdChanged() { holder.syncProps() }
                    function onLyricModeChanged() { holder.syncProps() }
                    function onActiveChanged() { holder.syncProps() }
                    function onPlayingChanged() { holder.syncProps() }
                    function onControllerChanged() { holder.syncProps() }
                    function onPlaneMaskChanged() { holder.syncProps() }
                    function onVisibleChanged() { holder.syncProps() }
                }
            }
        }
    }

    // 3. Captura passiva de mouse/touch (nunca consome cliques, seek ou rolagem).
    HoverHandler {
        id: passiveHover
        enabled: overlay.visible && !overlay.isStaticMode
        onPointChanged: {
            const item = particleLoader.item && particleLoader.item.nativeItem
            if (item && hovered)
                item.injectPointerMove(1, point.position.x, point.position.y)
        }
        onHoveredChanged: {
            const item = particleLoader.item && particleLoader.item.nativeItem
            if (item && !hovered)
                item.injectPointerUp(1)
        }
    }
}
