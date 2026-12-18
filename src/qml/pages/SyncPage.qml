import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Page {
    id: root

    signal closeRequested()

    property bool scanning: false
    property string scanResult: ""
    property bool importSuccess: false
    property int importedAccounts: 0
    property int importedChannels: 0

    background: Rectangle {
        color: "#0e0e10"
    }

    header: ToolBar {
        height: 56
        background: Rectangle { color: "#18181b" }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8

            ToolButton {
                icon.source: "qrc:/icons/close.svg"
                icon.color: "#efeff1"
                onClicked: root.closeRequested()
            }

            Label {
                text: "Import from Desktop"
                font.pixelSize: 18
                font.bold: true
                color: "#efeff1"
                Layout.fillWidth: true
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 24

        // Instructions
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: "Scan QR Code"
                font.pixelSize: 20
                font.bold: true
                color: "#efeff1"
            }

            Label {
                text: "Open StreamChat on your desktop, go to Settings > Sync to Mobile, and scan the QR code displayed there."
                font.pixelSize: 14
                color: "#a1a1aa"
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }

        // Camera preview / Scanner
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 300
            color: "#27272a"
            radius: 12

            // TODO: Integrate with camera and QR scanner
            // For now, show placeholder

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 16

                Label {
                    text: "\uD83D\uDCF7"
                    font.pixelSize: 64
                    Layout.alignment: Qt.AlignHCenter
                }

                Label {
                    visible: !scanning
                    text: "Tap to scan QR code"
                    font.pixelSize: 14
                    color: "#a1a1aa"
                    Layout.alignment: Qt.AlignHCenter
                }

                BusyIndicator {
                    visible: scanning
                    Layout.alignment: Qt.AlignHCenter
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (!scanning) {
                        scanning = true
                        // TODO: Start camera and QR scanning
                        // For demo, simulate scan after delay
                        scanTimer.start()
                    }
                }
            }
        }

        // Result display
        Rectangle {
            visible: importSuccess
            Layout.fillWidth: true
            Layout.preferredHeight: 100
            color: "#14532d"
            radius: 12

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 8

                Label {
                    text: "\u2713 Import Successful"
                    font.pixelSize: 18
                    font.bold: true
                    color: "#4ade80"
                    Layout.alignment: Qt.AlignHCenter
                }

                Label {
                    text: importedAccounts + " accounts, " + importedChannels + " channels imported"
                    font.pixelSize: 14
                    color: "#86efac"
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }

        Item { Layout.fillHeight: true }

        // Manual entry option
        Button {
            Layout.fillWidth: true
            text: "Enter Code Manually"
            flat: true

            onClicked: manualEntryDialog.open()
        }
    }

    // Demo timer - remove when real camera is implemented
    Timer {
        id: scanTimer
        interval: 2000
        onTriggered: {
            scanning = false
            // Simulate failure for demo
            errorDialog.open()
        }
    }

    // Manual entry dialog
    Dialog {
        id: manualEntryDialog
        modal: true
        focus: true
        Overlay.modal: DimBackground {}
        title: "Enter Sync Code"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        width: Math.max(1, root.width - 48)

        TextField {
            id: manualCodeField
            width: parent.width
            placeholderText: "Paste sync code here..."
        }

        onAccepted: {
            if (manualCodeField.text.trim() !== "") {
                let success = bridge.importSyncPayload(manualCodeField.text.trim())
                if (success) {
                    // Success handled by signal
                } else {
                    errorDialog.open()
                }
                manualCodeField.text = ""
            }
        }
    }

    // Error dialog
    Dialog {
        id: errorDialog
        modal: true
        focus: true
        Overlay.modal: DimBackground {}
        title: "Import Failed"
        standardButtons: Dialog.Ok
        anchors.centerIn: parent
        width: Math.max(1, root.width - 48)

        contentItem: Item {
            implicitHeight: errorMessage.implicitHeight
            Text {
                id: errorMessage
                font: errorDialog.font
                color: errorDialog.palette.windowText
                text: "Could not import data. Please make sure you're scanning a valid QR code from StreamChat desktop app."
                wrapMode: Text.Wrap
                width: Math.max(1, root.width - 48 - errorDialog.leftPadding - errorDialog.rightPadding)
            }
        }
    }

    // Handle sync signals
    Connections {
        target: bridge

        function onSyncCompleted(accounts, channels) {
            scanning = false
            importSuccess = true
            importedAccounts = accounts
            importedChannels = channels
        }

        function onSyncFailed(error) {
            scanning = false
            errorDialog.open()
        }
    }
}
