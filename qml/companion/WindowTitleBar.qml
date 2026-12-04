import QtQuick
import QtQuick.Controls

// Barra de título própria (Tonalify, IndieTonal e Tonal Hub): arrastar, duplo clique para
// maximizar/restaurar e os botões minimizar, maximizar/restaurar e fechar nas cores do app.
// A parte nativa (bordas, Aero Snap, sombra, maximizar sem cobrir a barra de tarefas) está em
// src/WindowFrame.h.
Rectangle {
    id: bar
    objectName: "windowTitleBar"
    required property var window
    property color ink: "#f5f5f5"
    property color inkMuted: Qt.rgba(ink.r, ink.g, ink.b, 0.72)
    property color hover: Qt.rgba(1, 1, 1, 0.1)
    property color pressed: Qt.rgba(1, 1, 1, 0.18)
    readonly property bool maximized: window && window.visibility === Window.Maximized
    // Em tela cheia (letra em tela cheia) a barra some.
    visible: !!window && window.visibility !== Window.FullScreen
    implicitHeight: visible ? 32 : 0
    implicitWidth: 400

    function toggleMaximized() {
        if (bar.maximized) bar.window.showNormal()
        else bar.window.showMaximized()
    }

    MouseArea {
        id: drag
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onPressed: bar.window.startSystemMove()
        onDoubleClicked: bar.toggleMaximized()
    }

    Label {
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.right: buttons.left
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: bar.window ? bar.window.title : ""
        textFormat: Text.PlainText
        color: bar.inkMuted
        font.pixelSize: 12
        elide: Text.ElideRight
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom

        CaptionButton {
            objectName: "windowMinimize"
            description: "Minimizar"
            onClicked: bar.window.showMinimized()
            Rectangle { anchors.centerIn: parent; width: 10; height: 1; color: parent.glyph }
        }
        CaptionButton {
            objectName: "windowMaximize"
            description: bar.maximized ? "Restaurar" : "Maximizar"
            onClicked: bar.toggleMaximized()
            Rectangle {
                visible: !bar.maximized
                anchors.centerIn: parent; width: 10; height: 10
                color: "transparent"; border.width: 1; border.color: parent.glyph
            }
            Item {
                visible: bar.maximized
                anchors.centerIn: parent; width: 10; height: 10
                Rectangle { x: 2; y: 0; width: 8; height: 8; color: "transparent"; border.width: 1; border.color: parent.parent.glyph }
                Rectangle { x: 0; y: 2; width: 8; height: 8; color: bar.color; border.width: 1; border.color: parent.parent.glyph }
            }
        }
        CaptionButton {
            objectName: "windowClose"
            description: "Fechar"
            danger: true
            onClicked: bar.window.close()
            Rectangle { anchors.centerIn: parent; width: 13; height: 1; rotation: 45; antialiasing: true; color: parent.glyph }
            Rectangle { anchors.centerIn: parent; width: 13; height: 1; rotation: -45; antialiasing: true; color: parent.glyph }
        }
    }

    component CaptionButton: AbstractButton {
        id: button
        property string description
        property bool danger: false
        readonly property color glyph: danger && (hovered || down) ? "#ffffff" : bar.ink
        width: 46
        height: bar.height
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        Accessible.name: description
        ToolTip.visible: hovered
        ToolTip.delay: 700
        ToolTip.text: description
        background: Rectangle {
            color: button.danger ? (button.down ? "#a12117" : button.hovered ? "#c42b1c" : "transparent")
                                 : (button.down ? bar.pressed : button.hovered ? bar.hover : "transparent")
        }
    }
}
