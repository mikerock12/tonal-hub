import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

// Backup do menu principal (Tonalify e IndieTonal): Google Drive, exportar e restaurar arquivo.
// Abre só as janelas de backup; não abre o painel Sua música.
Item {
    id: actions
    objectName: "backupActions"
    required property var controller
    readonly property var drive: controller ? controller.driveSync || null : null
    readonly property bool driveReady: !!drive && drive.available
    // Mensagem do controlador que responde a uma ação iniciada aqui (exportar/restaurar).
    property bool awaiting: false

    function run(action) {
        if (action === "sync") syncNow()
        else if (action === "configure") configure()
        else if (action === "export") backupSave.open()
        else if (action === "restore") restoreConfirm.open()
    }
    function syncNow() {
        if (!driveReady) { configure(); return }
        if (!drive.connected) { configure(); return }
        if (!drive.busy) drive.syncNow()
        syncStatus.open()
    }
    function configure() {
        if (!drive) { result.show("Backup no Google Drive", "O backup no Google Drive não está disponível neste player."); return }
        if (driveLoader.item) driveLoader.item.open()
        else driveLoader.setSource("qrc:/companion/qml/companion/DriveSyncDialog.qml", {sync: drive})
    }

    Loader { id: driveLoader; onLoaded: item.open() }

    Dialog {
        id: syncStatus
        objectName: "backupSyncStatus"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.max(320, Math.min(460, (parent ? parent.width : 500) - 40))
        title: "Backup no Google Drive"
        standardButtons: Dialog.Close
        ColumnLayout {
            width: parent.width
            spacing: 10
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: actions.drive ? "Conta: " + actions.drive.email : ""
            }
            Label {
                objectName: "backupSyncStatusText"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: !actions.drive ? "" : actions.drive.busy ? "Fazendo backup e sincronizando…" : (actions.drive.status || "Backup em dia.")
            }
            ProgressBar { Layout.fillWidth: true; indeterminate: true; visible: !!actions.drive && actions.drive.busy }
        }
    }

    Dialog {
        id: progress
        objectName: "backupProgress"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        closePolicy: Popup.NoAutoClose
        title: "Backup da biblioteca"
        ColumnLayout {
            Label { text: ((actions.controller ? actions.controller.backupBytes || 0 : 0) / 1048576).toFixed(1) + " MiB processados" }
            ProgressBar { indeterminate: true; Layout.fillWidth: true }
            Button { text: "Cancelar"; onClicked: actions.controller.cancelBackup() }
        }
    }

    Dialog {
        id: result
        objectName: "backupResult"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.max(320, Math.min(460, (parent ? parent.width : 500) - 40))
        standardButtons: Dialog.Ok
        property alias text: resultText.text
        function show(heading, message) { title = heading; text = message; open() }
        ColumnLayout {
            width: parent.width
            Label { id: resultText; objectName: "backupResultText"; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }

    Connections {
        target: actions.controller
        ignoreUnknownSignals: true
        function onBackupChanged() {
            if (actions.controller.backupBusy && !progress.opened) progress.open()
            else if (!actions.controller.backupBusy && progress.opened) progress.close()
        }
        function onMessage(text) {
            if (!actions.awaiting) return
            actions.awaiting = false
            result.show("Backup", text)
        }
    }

    FileDialog {
        id: backupSave
        title: "Exportar backup para um arquivo"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "tonal-backup"
        nameFilters: ["Backup Tonal (*.tonal-backup)"]
        onAccepted: {
            actions.awaiting = true
            const started = typeof actions.controller.exportFullBackup === "function" ? actions.controller.exportFullBackup(selectedFile) : actions.controller.exportBackup(selectedFile)
            if (started === false) actions.awaiting = false
        }
    }
    Dialog {
        id: restoreConfirm
        objectName: "backupRestoreConfirm"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.max(320, Math.min(550, (parent ? parent.width : 600) - 40))
        title: "Restaurar backup de um arquivo"
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Restaurar substitui a biblioteca e o histórico deste player pelo conteúdo do arquivo. Exporte um backup antes, se quiser guardar o estado atual."
            }
        }
        onAccepted: backupOpen.open()
    }
    FileDialog {
        id: backupOpen
        title: "Restaurar backup deste player"
        nameFilters: ["Backup Tonal (*.tonal-backup *.json)"]
        onAccepted: {
            actions.awaiting = true
            const started = typeof actions.controller.restoreFullBackup === "function" ? actions.controller.restoreFullBackup(selectedFile) : actions.controller.restoreBackup(selectedFile)
            if (started === false) actions.awaiting = false
        }
    }
}
