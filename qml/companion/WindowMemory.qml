import QtQuick
import QtCore

// Lembra como a janela principal foi fechada: tamanho e posição normais (restaurada) e se estava
// maximizada. Ao abrir, volta ao mesmo lugar; se aquela área não existe mais (monitor removido,
// resolução menor), centraliza na tela principal. Minimizada ao fechar conta como o estado
// anterior. Tela cheia (letra) não é gravada.
// A janela deve começar com visible: false; restore() a mostra no estado lembrado.
Item {
    id: memory
    required property var window
    property string category: "window"
    property bool restored: false
    property bool maximized: false

    Settings {
        id: saved
        category: memory.category
        property int x: 0
        property int y: 0
        property int width: 0
        property int height: 0
        property bool maximized: false
        property bool known: false
    }

    // Parte da janela que precisa ficar numa tela para ela ser alcançável (barra de título).
    function reachable(x, y, w, h) {
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; i++) {
            const s = screens[i]
            const left = Math.max(x, s.virtualX), right = Math.min(x + w, s.virtualX + s.width)
            if (right - left >= 120 && y >= s.virtualY - 4 && y + 32 <= s.virtualY + s.height) return true
        }
        return false
    }

    function restore() {
        const w = window
        // Versões até a 0.21.0 gravavam só x/y/largura/altura (sem "known") nesta mesma categoria.
        const has = saved.known || (saved.width > 0 && saved.height > 0)
        if (has && saved.width >= w.minimumWidth && saved.height >= w.minimumHeight) {
            w.width = saved.width
            w.height = saved.height
        }
        if (has && reachable(saved.x, saved.y, w.width, w.height)) {
            w.x = saved.x
            w.y = saved.y
        } else {
            const s = Qt.application.screens.length ? Qt.application.screens[0] : null
            if (s) {
                w.width = Math.min(w.width, s.desktopAvailableWidth)
                w.height = Math.min(w.height, s.desktopAvailableHeight)
                w.x = s.virtualX + Math.max(0, (s.width - w.width) / 2)
                w.y = s.virtualY + Math.max(0, (s.height - w.height) / 2)
            }
        }
        maximized = has && saved.maximized
        restored = true
        if (maximized) w.showMaximized()
        else w.showNormal()
    }

    function remember() {
        if (!restored) return
        const v = window.visibility
        if (v === Window.Windowed) {
            saved.x = window.x
            saved.y = window.y
            saved.width = window.width
            saved.height = window.height
            maximized = false
        } else if (v === Window.Maximized) {
            maximized = true
        } else if (v === Window.Hidden && !window.visible) {
            return
        }
        saved.maximized = maximized
        saved.known = true
    }

    // Grava o tamanho normal só depois que a transição termina (maximizar muda x/largura antes
    // de a visibilidade virar Maximized).
    Timer { id: settle; interval: 400; onTriggered: memory.remember() }
    Connections {
        target: memory.window
        function onXChanged() { settle.restart() }
        function onYChanged() { settle.restart() }
        function onWidthChanged() { settle.restart() }
        function onHeightChanged() { settle.restart() }
        function onVisibilityChanged() { settle.restart() }
        function onClosing() { settle.stop(); memory.remember() }
    }
    Component.onCompleted: Qt.callLater(restore)
}
