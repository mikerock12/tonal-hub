import QtQuick
import QtQuick.Window

// Corner scene of the player cover. Frames decode one at a time (cache: false keeps
// memory flat) and only while music plays; otherwise the current frame is held.
AnimatedImage {
    id: santa
    property bool musicPlaying: false
    property bool animationAllowed: true
    property string poseOverride: ""
    readonly property string clipBase: "qrc:/companion/resources/seasonal/"
    readonly property var living: typeof livingScene !== "undefined" ? livingScene : null
    readonly property var dir: living && living.director ? living.director : null
    readonly property bool pausedByLiving: !!(living && living.settings && (living.settings.decorativePaused || living.settings.reduceMotion))
    readonly property bool enabledByLiving: !(living && living.settings && living.settings.santaEnabled === false)
    readonly property bool lowBudgetProfile: !!(living && (living.effectiveProfile === "eco" || living.effectiveProfile === "static"))
    readonly property string requestedPose: poseOverride.length > 0 ? poseOverride : (dir && dir.santaPose ? String(dir.santaPose) : "dance-a")
    readonly property string desiredClipFile: (lowBudgetProfile && poseOverride.length === 0) ? "santa.webp" : clipFileForPose(requestedPose)
    property string activeClipFile: "santa.webp"
    property double lastSwitchMs: 0
    property real clipFade: 1.0
    readonly property bool staticProfile: !!(living && living.effectiveProfile === "static")
    readonly property bool poked: !!(dir && dir.poked)
    property int pokeCount: 0
    // Dança com a música; um clique (ou passar o mouse) faz ele tocar o sino ou acenar
    // por um instante, mesmo com a música pausada.
    readonly property bool animationRunning: visible && enabledByLiving && (musicPlaying || poked) && animationAllowed && !pausedByLiving && !staticProfile && (!Window.window || Window.window.active)

    function clipFileForPose(pose) {
        switch (pose) {
        case "idle":
        case "paused":
        case "buffering":
            return "santa_idle.webp"
        case "sway":
            return "santa_sway.webp"
        case "dance-b":
            return "santa_dance_b.webp"
        case "accent":
            return "santa_accent.webp"
        case "handoff":
            return "santa_handoff.webp"
        case "skip-turn":
            return "santa_skip.webp"
        case "farewell":
            return "santa_farewell.webp"
        case "dance-a":
        default:
            return "santa.webp"
        }
    }

    function isUrgentPose(pose) {
        return pose === "accent" || pose === "handoff" || pose === "skip-turn" || pose === "farewell"
    }

    function applyDesiredClip(animateFade) {
        if (activeClipFile === desiredClipFile)
            return
        activeClipFile = desiredClipFile
        lastSwitchMs = Date.now()
        if (animateFade && enabledByLiving && !(living && living.settings && living.settings.reduceMotion)) {
            clipFadeAnim.restart()
        } else {
            clipFadeAnim.stop()
            clipFade = 1.0
        }
    }

    function syncDesiredClip() {
        if (poseOverride.length > 0) {
            clipSwitchTimer.stop()
            applyDesiredClip(false)
            return
        }
        if (living === null) {
            clipSwitchTimer.stop()
            applyDesiredClip(false)
            return
        }
        if (desiredClipFile === activeClipFile) {
            clipSwitchTimer.stop()
            return
        }
        const urgent = isUrgentPose(requestedPose)
        const now = Date.now()
        const elapsed = lastSwitchMs > 0 ? (now - lastSwitchMs) : 2500
        if (urgent || lastSwitchMs === 0 || elapsed >= 2500) {
            clipSwitchTimer.stop()
            applyDesiredClip(true)
        } else {
            clipSwitchTimer.interval = Math.max(80, Math.round(2500 - elapsed))
            if (!clipSwitchTimer.running)
                clipSwitchTimer.start()
        }
    }

    onDesiredClipFileChanged: syncDesiredClip()
    Component.onCompleted: syncDesiredClip()

    Timer {
        id: clipSwitchTimer
        repeat: false
        interval: 2500
        onTriggered: santa.applyDesiredClip(true)
    }

    NumberAnimation {
        id: clipFadeAnim
        target: santa
        property: "clipFade"
        from: 0.78
        to: 1.0
        duration: 180
        easing.type: Easing.OutCubic
    }

    source: visible && enabledByLiving ? (clipBase + activeClipFile) : ""
    asynchronous: true
    cache: false
    smooth: true
    fillMode: Image.PreserveAspectFit
    paused: !animationRunning
    opacity: enabledByLiving ? clipFade : 0.0
    transform: [
        Scale {
            origin.x: santa.width * 0.5; origin.y: santa.height * 0.85
            xScale: santa.dir && santa.animationRunning ? (santa.dir.santaBounceScale || 1.0) : 1.0
            yScale: santa.dir && santa.animationRunning ? (santa.dir.santaBounceScale || 1.0) : 1.0
        },
        Rotation {
            origin.x: santa.width * 0.5; origin.y: santa.height * 0.85
            angle: santa.dir && santa.animationRunning ? (santa.dir.santaTiltDeg || 0.0) : 0.0
        },
        Translate {
            x: santa.dir && santa.animationRunning ? (santa.dir.santaOffsetX || 0.0) * santa.width : 0.0
            y: santa.dir && santa.animationRunning ? (santa.dir.santaOffsetY || 0.0) * santa.height : 0.0
        }
    ]
    HoverHandler {
        id: santaHover
        enabled: santa.visible && santa.enabledByLiving && !santa.pausedByLiving && !santa.staticProfile
        cursorShape: Qt.PointingHandCursor
        onHoveredChanged: if (hovered && santa.living && typeof santa.living.pokeSanta === "function" && !santa.poked) santa.living.pokeSanta("farewell")
    }
    TapHandler {
        enabled: santaHover.enabled
        onTapped: {
            if (!santa.living || typeof santa.living.pokeSanta !== "function") return
            santa.pokeCount++
            santa.living.pokeSanta(santa.pokeCount % 2 === 1 ? "accent" : "skip-turn")
        }
    }
    Rectangle {
        z: -1
        visible: santa.visible && santa.enabledByLiving
        width: santa.width * 0.68
        height: Math.max(6, santa.height * 0.11)
        radius: height / 2
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        color: "#55040b14"
    }
}
