import QtQuick
import QtQuick.Window

Item {
    id: stage
    objectName: "viradaBadge"
    required property bool armed
    required property int musicVolume
    property var canvas: null
    readonly property bool watching: armed && !!Window.window && Window.window.active
    visible: watching && inSeason
    property bool inSeason: false
    enabled: false
    function elapsed(now) {
        const sec = now.getHours()*3600 + now.getMinutes()*60 + now.getSeconds()
        if (now.getMonth()===11 && now.getDate()===31 && sec>=86390)
            return (sec-86400)*1000 + now.getMilliseconds()
        if (now.getMonth()===0 && now.getDate()===1 && sec<15)
            return sec*1000 + now.getMilliseconds()
        return -10001
    }
    function refresh() {
        pulse.stop()
        const now = new Date()
        const ms = elapsed(now)
        inSeason = watching && ms >= -10000
        if (inSeason) {
            if (!canvas)
                canvas = Qt.createQmlObject('import QtQuick; import TonalLiving 1.0; ViradaCanvas { anchors.fill: parent }', stage)
            canvas.present(ms, now.getFullYear(), livingScene.settings.particlesEnabled !== false, musicVolume)
        } else if (canvas) {
            canvas.clear()
            canvas.destroy()
            canvas = null
        }
        if (watching) {
            pulse.interval = inSeason ? 66 : Math.min(60000, 60000-now.getSeconds()*1000-now.getMilliseconds(),
                now.getSeconds()<50 ? 50000-now.getSeconds()*1000-now.getMilliseconds() : 60000)
            pulse.start()
        }
    }
    Timer { id: pulse; onTriggered: stage.refresh() }
    onWatchingChanged: refresh()
    onMusicVolumeChanged: if (inSeason) refresh()
}
