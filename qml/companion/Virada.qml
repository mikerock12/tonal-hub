import QtQuick
import QtQuick.Window

Item {
    id: stage
    objectName: "viradaBadge"
    required property bool armed
    required property int musicVolume
    property bool christmas: false
    property bool preview: false
    property var canvas: null
    signal finished()
    readonly property bool watching: armed && !!Window.window && Window.window.active
    visible: watching && inSeason
    property bool inSeason: false
    enabled: false

    function elapsed(now) {
        const sec = now.getHours()*3600 + now.getMinutes()*60 + now.getSeconds()
        const day = now.getDate(), month = now.getMonth()
        if (month===11 && day===(christmas ? 24 : 31) && sec>=86390)
            return (sec-86400)*1000 + now.getMilliseconds()
        if ((christmas ? month===11 && day===25 : month===0 && day===1) && sec<15)
            return sec*1000 + now.getMilliseconds()
        return -10001
    }
    function clear() {
        pulse.stop()
        inSeason = false
        if (canvas) {
            canvas.clear()
            canvas.destroy()
            canvas = null
        }
    }
    function refresh() {
        if (!watching) {
            clear()
            if (preview && armed) finished()
            return
        }
        const now = new Date()
        let ms = elapsed(now)
        if (preview || ms>=-10000) {
            inSeason = true
            if (!canvas)
                canvas = Qt.createQmlObject('import QtQuick; import TonalLiving 1.0; ViradaCanvas { anchors.fill: parent }', stage)
            if (preview) ms = canvas.previewMs()
            if (ms>=15000) {
                clear()
                finished()
                return
            }
            const particles = typeof livingScene==="undefined" || livingScene.settings.particlesEnabled!==false
            canvas.present(ms, now.getFullYear()+(preview ? 1 : 0), particles, musicVolume, christmas)
            pulse.interval = 67
        } else {
            clear()
            const withinMinute = now.getSeconds()*1000 + now.getMilliseconds()
            pulse.interval = (withinMinute<50000 ? 50000 : 60000)-withinMinute
        }
        pulse.restart()
    }
    Timer { id: pulse; onTriggered: stage.refresh() }
    // O Popup ainda pode estar ligando sua janela durante a notificação.
    onWatchingChanged: {
        if (!watching) clear()
        Qt.callLater(stage.refresh)
    }
    onChristmasChanged: if (watching) Qt.callLater(stage.refresh)
    onMusicVolumeChanged: if (inSeason) refresh()
}
