import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Backup no Google Drive (DriveSync): e-mail, confirmação no navegador e frequência.
Dialog {
    id: dialog
    required property var sync
    title: "Backup no Google Drive"
    parent: Overlay.overlay
    modal: true
    anchors.centerIn: parent
    width: Math.min(560, (parent ? parent.width : 600) - 40)
    standardButtons: Dialog.Close
    property bool confirmDisconnect: false

    readonly property var frequencies: [
        {value: "open", text: "Toda vez que abrir o app"},
        {value: "daily", text: "Diariamente"},
        {value: "weekly", text: "Semanalmente"},
        {value: "manual", text: "Só quando eu tocar em Fazer backup agora"}
    ]

    ColumnLayout {
        width: parent.width
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: "Preferências, favoritas, playlists pessoais, escutas e estatísticas vão para uma pasta oculta do app no seu próprio Google Drive. " +
                  "Usando o mesmo e-mail no Windows e no Android, os dois ficam com as mesmas informações. " +
                  "Senhas, tokens e letras completas não são enviados."
        }

        Label {
            visible: !dialog.sync.available
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: "#ffcc8d"
            text: "Esta compilação não tem o cliente do Google configurado; o backup no Drive está indisponível."
        }

        ColumnLayout {
            visible: dialog.sync.available && !dialog.sync.connected
            Layout.fillWidth: true
            spacing: 8
            Label { text: "E-mail da sua conta Google" }
            TextField {
                id: emailField
                Layout.fillWidth: true
                placeholderText: "voce@gmail.com"
                inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase
                enabled: !dialog.sync.waitingBrowser
                onAccepted: if (connectButton.enabled) connectButton.clicked()
            }
            RowLayout {
                Button {
                    id: connectButton
                    text: dialog.sync.waitingBrowser ? "Aguardando o navegador…" : "Confirmar e ligar o backup"
                    enabled: !dialog.sync.waitingBrowser && emailField.text.indexOf("@") > 0
                    highlighted: true
                    onClicked: dialog.sync.connectAccount(emailField.text)
                }
                Button {
                    visible: dialog.sync.waitingBrowser
                    text: "Cancelar"
                    onClicked: dialog.sync.cancelConnect()
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                opacity: 0.75
                text: "O navegador abre a página do Google para você confirmar. O Tonal só pede acesso à pasta do próprio app no Drive, sem ver seus outros arquivos."
            }
        }

        ColumnLayout {
            visible: dialog.sync.connected
            Layout.fillWidth: true
            spacing: 8
            Label { text: "Conta: " + dialog.sync.email; textFormat: Text.PlainText; font.bold: true }
            Label { text: "Frequência do backup" }
            ComboBox {
                id: frequencyBox
                Layout.fillWidth: true
                model: dialog.frequencies
                textRole: "text"
                valueRole: "value"
                currentIndex: Math.max(0, dialog.frequencies.findIndex(f => f.value === dialog.sync.frequency))
                onActivated: dialog.sync.frequency = currentValue
            }
            RowLayout {
                Button {
                    text: dialog.sync.busy ? "Sincronizando…" : "Fazer backup agora"
                    enabled: !dialog.sync.busy
                    highlighted: true
                    onClicked: dialog.sync.syncNow()
                }
                Button {
                    text: dialog.confirmDisconnect ? "Confirmar: desligar" : "Desligar backup"
                    onClicked: {
                        if (!dialog.confirmDisconnect) { dialog.confirmDisconnect = true; return }
                        dialog.confirmDisconnect = false
                        dialog.sync.disconnectAccount()
                    }
                }
            }
            Label {
                visible: dialog.confirmDisconnect
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                opacity: 0.75
                text: "Desligar não apaga nada: a biblioteca deste aparelho e os arquivos já enviados ao Drive continuam."
            }
        }

        BusyIndicator { visible: dialog.sync.busy || dialog.sync.waitingBrowser; running: visible; Layout.alignment: Qt.AlignHCenter }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: dialog.sync.status
            opacity: 0.9
        }
    }
    onClosed: confirmDisconnect = false
}
