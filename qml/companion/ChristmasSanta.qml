import QtQuick
import QtQuick.Window

// Corner scene of the player cover. Frames decode one at a time (cache: false keeps
// memory flat) and only while music plays; otherwise the current frame is held.
// 0.23.2: two layers crossfade between clips once the new one is decoded; the dance
// clips follow the detected tempo and a tap picks a reaction (beer, guitar, song,
// wave, bell) or, sometimes, a tickle with a "Hô hô hô!" balloon.
Item {
    id: santa
    property bool musicPlaying: false
    property bool animationAllowed: true
    property string poseOverride: ""
    readonly property string clipBase: "qrc:/companion/resources/seasonal/"
    property var living: typeof livingScene !== "undefined" ? livingScene : null
    readonly property var dir: living && living.director ? living.director : null
    readonly property bool pausedByLiving: !!(living && living.settings && (living.settings.decorativePaused || living.settings.reduceMotion))
    readonly property bool enabledByLiving: !(living && living.settings && living.settings.santaEnabled === false)
    readonly property bool lowBudgetProfile: !!(living && (living.effectiveProfile === "eco" || living.effectiveProfile === "static"))
    readonly property bool poked: !!(dir && dir.poked)
    readonly property string requestedPose: poseOverride.length > 0 ? poseOverride : (dir && dir.santaPose ? String(dir.santaPose) : "dance-a")
    // eco/static keep the original clip, except for a reaction the user asked for.
    readonly property string desiredClipFile: (lowBudgetProfile && poseOverride.length === 0 && !poked) ? "santa.webp" : clipFileForPose(requestedPose)
    readonly property bool staticProfile: !!(living && living.effectiveProfile === "static")
    readonly property bool animationRunning: visible && enabledByLiving && (musicPlaying || poked) && animationAllowed && !pausedByLiving && !staticProfile && (!Window.window || Window.window.active)
    readonly property bool tempoPose: ["dance-a", "dance-b", "guitar", "sing", "sway"].indexOf(requestedPose) >= 0
    readonly property real clipSpeed: tempoPose && dir && dir.santaTempo > 0 ? Math.max(0.8, Math.min(1.35, dir.santaTempo)) : 1.0

    // Layer that is on screen; the other one decodes the next clip.
    property int frontLayer: 0
    readonly property var front: frontLayer === 0 ? layerA : layerB
    readonly property var back: frontLayer === 0 ? layerB : layerA
    property string activeClipFile: "santa.webp"
    property string pendingClipFile: ""
    property double lastSwitchMs: 0
    property real fade: 1.0 // 0..1 from front to back during a crossfade

    // Test surface kept from the single-image version.
    readonly property int status: front.status
    readonly property int frameCount: front.frameCount
    readonly property int currentFrame: front.currentFrame

    property int pokeCount: 0
    property double lastTapMs: 0
    property bool tickling: false
    property bool balloonShown: false

    readonly property var clipMs: ({
        "accent": 1440, "farewell": 1710, "beer": 1700, "guitar": 1600,
        "sing": 1700, "tickle": 1260, "dance-b": 1600, "skip-turn": 1200
    })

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
        case "beer":
            return "santa_beer.webp"
        case "guitar":
            return "santa_guitar.webp"
        case "sing":
            return "santa_sing.webp"
        case "tickle":
            return "santa_tickle.webp"
        case "dance-a":
        default:
            return "santa.webp"
        }
    }

    function isUrgentPose(pose) {
        return poked || pose === "accent" || pose === "handoff" || pose === "skip-turn" || pose === "farewell" || pose === "tickle"
    }

    function smoothAllowed() {
        return enabledByLiving && !(living && living.settings && living.settings.reduceMotion)
    }

    function finishSwap() {
        crossfade.stop()
        frontLayer = 1 - frontLayer
        activeClipFile = pendingClipFile
        pendingClipFile = ""
        fade = 0.0
        back.source = ""   // frees the decoder of the old clip
    }

    function startSwap() {
        if (pendingClipFile.length === 0 || back.status !== AnimatedImage.Ready)
            return
        lastSwitchMs = Date.now()
        if (smoothAllowed() && visible) {
            fade = 0.0
            crossfade.restart()
        } else {
            finishSwap()
        }
    }

    function applyDesiredClip() {
        if (desiredClipFile === activeClipFile) {
            if (pendingClipFile.length > 0) {   // went back before the swap: drop it
                crossfade.stop()
                fade = 0.0
                pendingClipFile = ""
                back.source = ""
            }
            return
        }
        if (desiredClipFile === pendingClipFile)
            return
        crossfade.stop()
        fade = 0.0
        pendingClipFile = desiredClipFile
        back.source = ""
        back.source = clipBase + pendingClipFile
        if (back.status === AnimatedImage.Ready)
            startSwap()
    }

    // Hidden or switched off: no decoder stays loaded (same as the single-image version).
    function refreshSources() {
        if (!visible || !enabledByLiving) {
            crossfade.stop()
            fade = 0.0
            pendingClipFile = ""
            layerA.source = ""
            layerB.source = ""
            return false
        }
        if (front.source.toString().length === 0)
            front.source = clipBase + activeClipFile
        return true
    }

    function syncDesiredClip() {
        if (!refreshSources()) {
            clipSwitchTimer.stop()
            return
        }
        if (poseOverride.length > 0 || living === null) {
            clipSwitchTimer.stop()
            applyDesiredClip()
            return
        }
        const elapsed = lastSwitchMs > 0 ? (Date.now() - lastSwitchMs) : 1200
        if (isUrgentPose(requestedPose) || desiredClipFile === activeClipFile || elapsed >= 1200) {
            clipSwitchTimer.stop()
            applyDesiredClip()
        } else {
            clipSwitchTimer.interval = Math.max(80, Math.round(1200 - elapsed))
            if (!clipSwitchTimer.running)
                clipSwitchTimer.start()
        }
    }

    function pickReaction() {
        const now = Date.now()
        const quickRepeat = now - lastTapMs < 1500
        lastTapMs = now
        pokeCount++
        // Repeated taps tickle him more often.
        if (Math.random() < (quickRepeat ? 0.7 : 0.3))
            return "tickle"
        const options = ["farewell", "beer", "guitar", "sing", "accent"]
        return options[Math.floor(Math.random() * options.length) % options.length]
    }

    function react(pose) {
        if (!living || typeof living.pokeSanta !== "function")
            return
        const cycles = pose === "tickle" ? 2 : 1
        living.pokeSanta(pose, (clipMs[pose] || 1600) * cycles)
        if (smoothAllowed())
            squash.restart()
        if (pose === "tickle" || pose === "sing") {
            balloonShown = true
            balloonTimer.restart()
        }
    }

    onDesiredClipFileChanged: syncDesiredClip()
    onVisibleChanged: syncDesiredClip()
    onEnabledByLivingChanged: syncDesiredClip()
    Component.onCompleted: syncDesiredClip()

    Timer {
        id: clipSwitchTimer
        repeat: false
        interval: 1200
        onTriggered: santa.applyDesiredClip()
    }

    NumberAnimation {
        id: crossfade
        target: santa
        property: "fade"
        from: 0.0
        to: 1.0
        duration: 220
        easing.type: Easing.InOutQuad
        onFinished: santa.finishSwap()
    }

    // Short squash on touch and a shiver while tickled (both end on their own).
    SequentialAnimation {
        id: squash
        NumberAnimation { target: squashScale; property: "yScale"; to: 0.9; duration: 90; easing.type: Easing.OutQuad }
        NumberAnimation { target: squashScale; property: "yScale"; to: 1.05; duration: 120; easing.type: Easing.OutQuad }
        NumberAnimation { target: squashScale; property: "yScale"; to: 1.0; duration: 140; easing.type: Easing.InOutQuad }
    }
    SequentialAnimation {
        id: shiver
        loops: Animation.Infinite
        running: santa.poked && santa.requestedPose === "tickle" && santa.animationRunning && santa.smoothAllowed()
        onRunningChanged: if (!running) shiverShift.x = 0
        NumberAnimation { target: shiverShift; property: "x"; to: santa.width * 0.014; duration: 60 }
        NumberAnimation { target: shiverShift; property: "x"; to: -santa.width * 0.014; duration: 60 }
    }

    Timer {
        id: balloonTimer
        interval: 1700
        onTriggered: santa.balloonShown = false
    }

    Item {
        id: body
        anchors.fill: parent
        opacity: santa.enabledByLiving ? 1.0 : 0.0
        transform: [
            Scale {
                id: squashScale
                origin.x: santa.width * 0.5; origin.y: santa.height * 0.95
                xScale: 2.0 - yScale
                yScale: 1.0
            },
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
            },
            Translate { id: shiverShift; x: 0 }
        ]

        AnimatedImage {
            id: layerA
            objectName: "santaLayerA"
            anchors.fill: parent
            asynchronous: true
            cache: false
            smooth: true
            fillMode: Image.PreserveAspectFit
            paused: !santa.animationRunning
            speed: santa.frontLayer === 0 ? santa.clipSpeed : 1.0
            opacity: santa.frontLayer === 0 ? 1.0 - santa.fade : santa.fade
            visible: opacity > 0.001 && source.toString().length > 0
            onStatusChanged: if (status === AnimatedImage.Ready && santa.frontLayer === 1) santa.startSwap()
        }
        AnimatedImage {
            id: layerB
            objectName: "santaLayerB"
            anchors.fill: parent
            asynchronous: true
            cache: false
            smooth: true
            fillMode: Image.PreserveAspectFit
            paused: !santa.animationRunning
            speed: santa.frontLayer === 1 ? santa.clipSpeed : 1.0
            opacity: santa.frontLayer === 1 ? 1.0 - santa.fade : santa.fade
            visible: opacity > 0.001 && source.toString().length > 0
            onStatusChanged: if (status === AnimatedImage.Ready && santa.frontLayer === 0) santa.startSwap()
        }
    }

    Rectangle {
        id: balloon
        objectName: "santaBalloon"
        visible: opacity > 0.01
        opacity: santa.balloonShown && santa.enabledByLiving ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 160 } }
        width: balloonText.implicitWidth + santa.width * 0.12
        height: balloonText.implicitHeight + santa.width * 0.06
        radius: height / 2
        x: santa.width * 0.02 - width * 0.35
        y: -height * 0.55
        color: "#f7f9ff"
        border.color: "#cf1c19"
        border.width: Math.max(1, santa.width * 0.008)
        Text {
            id: balloonText
            anchors.centerIn: parent
            text: santa.requestedPose === "sing" ? "♪ Jingle bells! ♪" : "Hô hô hô!"
            color: "#8a1210"
            font.bold: true
            font.pixelSize: Math.max(9, santa.width * 0.085)
        }
    }

    HoverHandler {
        id: santaHover
        enabled: santa.visible && santa.enabledByLiving && !santa.pausedByLiving && !santa.staticProfile
        cursorShape: Qt.PointingHandCursor
        // Waves when the mouse arrives, unless he was just touched.
        onHoveredChanged: if (hovered && !santa.poked && Date.now() - santa.lastTapMs > 3000) santa.react("farewell")
    }
    TapHandler {
        enabled: santaHover.enabled
        onTapped: santa.react(santa.pickReaction())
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
