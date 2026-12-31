import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Logs dev (menu Configurações). Mostra o log de sistema gravado em segundo plano: falhas, erros,
// travamentos e também quando está tudo bem. O arquivo só sai daqui quando a pessoa salva ou copia.
Dialog {
    id: dlg
    property var log: typeof devLog !== "undefined" ? devLog : null
    property bool onlyProblems: false
    readonly property var rows: {
        const all = log ? log.entries : []
        return onlyProblems ? all.filter(e => e.problem) : all
    }
    modal: true
    title: "Logs dev"
    width: Math.min(820, parent ? parent.width - 32 : 820)
    height: Math.min(680, parent ? parent.height - 32 : 680)
    anchors.centerIn: parent
    padding: 18
    onAboutToShow: if (log) log.refresh()

    function levelColor(level) {
        switch (level) {
        case "OK": return "#8de8b0"
        case "AVISO": return "#ffcf8a"
        case "ERRO": return "#ff9b9b"
        case "QUEDA": return "#ff6f91"
        }
        return "#8dd3e8"
    }

    component Pill: Button {
        id: pill
        implicitHeight: 38
        leftPadding: 16; rightPadding: 16
        contentItem: Label {
            text: pill.text; color: pill.enabled ? "#eef3f7" : "#6f8494"; font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: height / 2
            color: pill.down ? "#2b4a60" : pill.hovered ? "#223a4c" : "#1a2a38"
            border.width: pill.activeFocus ? 2 : 1; border.color: pill.activeFocus ? "#5bb8e8" : "#2b4254"
        }
    }

    background: Rectangle { color: "#111a24"; radius: 16; border.width: 1; border.color: "#2b4254" }
    header: Label { text: dlg.title; color: "#eef3f7"; font.pixelSize: 20; font.bold: true; leftPadding: 18; topPadding: 16; bottomPadding: 4 }
    footer: RowLayout {
        spacing: 8
        Pill {
            objectName: "saveDevLog"
            text: "Exportar log…"
            enabled: !!dlg.log
            Layout.leftMargin: 18; Layout.bottomMargin: 14
            onClicked: { picker.selectedFile = dlg.log.suggestedFile(); picker.open() }
        }
        Pill { objectName: "copyDevLog"; text: "Copiar"; enabled: !!dlg.log; Layout.bottomMargin: 14; onClicked: dlg.log.copy() }
        Pill { objectName: "clearDevLog"; text: "Apagar registro"; enabled: !!dlg.log; Layout.bottomMargin: 14; onClicked: dlg.log.clear() }
        Item { Layout.fillWidth: true }
        Pill { objectName: "closeDevLog"; text: "Fechar"; Layout.rightMargin: 18; Layout.bottomMargin: 14; onClicked: dlg.close() }
    }
    FileDialog {
        id: picker
        title: "Exportar log de sistema"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: ["Texto (*.txt)"]
        onAccepted: dlg.log.save(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        Label {
            objectName: "devLogHeadline"
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: !dlg.log ? "O registro não está ativo nesta janela." : dlg.log.loading ? "Lendo o registro…" : dlg.log.headline
            color: !dlg.log || dlg.log.healthy ? "#8de8b0" : "#ff9b9b"
            font.pixelSize: 16; font.bold: true
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#9fb2c2"; font.pixelSize: 12
            text: "O app registra sozinho o que acontece com o áudio, o Spotify e a interface. O log fica neste computador e não leva conta, senha, token nem e-mail."
        }
        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                id: filter
                objectName: "devLogProblems"
                text: "Só falhas e avisos"
                checked: dlg.onlyProblems
                onToggled: dlg.onlyProblems = checked
                indicator: Rectangle {
                    x: 0; anchors.verticalCenter: parent.verticalCenter
                    width: 20; height: 20; radius: 5
                    color: filter.checked ? "#35a7ff" : "#0c131b"; border.width: 1; border.color: filter.activeFocus ? "#5bb8e8" : "#47657a"
                    Label { anchors.centerIn: parent; visible: filter.checked; text: "✓"; color: "#07131d"; font.pixelSize: 14; font.bold: true }
                }
                contentItem: Label { text: filter.text; color: "#eef3f7"; leftPadding: filter.indicator.width + 8; verticalAlignment: Text.AlignVCenter }
            }
            Item { Layout.fillWidth: true }
            Pill { objectName: "refreshDevLog"; text: "Atualizar"; enabled: !!dlg.log && !dlg.log.loading; onClicked: dlg.log.refresh() }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.fillHeight: true
            color: "#0c131b"; radius: 10; border.width: 1; border.color: "#223444"
            ListView {
                id: list
                objectName: "devLogList"
                anchors.fill: parent; anchors.margins: 8
                clip: true
                model: dlg.rows
                spacing: 6
                ScrollBar.vertical: ScrollBar {}
                delegate: Column {
                    required property var modelData
                    width: ListView.view.width - 12
                    Label {
                        width: parent.width; elide: Text.ElideRight
                        text: modelData.time + "  " + modelData.level + "  " + modelData.area
                        color: dlg.levelColor(modelData.level); font.pixelSize: 11; font.bold: true
                    }
                    Label { width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: modelData.text; color: "#dbe6ee"; font.pixelSize: 13 }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: list.count === 0 && !!dlg.log && !dlg.log.loading
                text: dlg.onlyProblems ? "Nenhuma falha ou aviso." : "Nada registrado ainda."
                color: "#9fb2c2"
            }
        }
        Label {
            objectName: "devLogNotice"
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            visible: text.length > 0
            text: dlg.log ? dlg.log.notice : ""; color: "#8dd3e8"; font.pixelSize: 12
        }
    }
}
