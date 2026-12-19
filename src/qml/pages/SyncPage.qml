import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Page {
    id: root

    signal closeRequested()

    property string result: ""
    property bool failed: false

    function countText(count, noun) {
        return count + " " + noun + (count === 1 ? "" : "s")
    }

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

        Label {
            text: "Copy your channels from the desktop app. There, open Settings > Phone and press Show Code."
            font.pixelSize: 14
            color: "#a1a1aa"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Button {
            text: "Scan Code"
            highlighted: true
            Layout.fillWidth: true
            onClicked: {
                root.result = ""
                bridge.scanSyncCode()
            }
        }

        Rectangle {
            visible: root.result !== ""
            color: root.failed ? "#450a0a" : "#14532d"
            radius: 12
            Layout.fillWidth: true
            Layout.preferredHeight: resultLabel.implicitHeight + 32

            Label {
                id: resultLabel
                objectName: "syncResult"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 16
                text: root.result
                font.pixelSize: 14
                color: root.failed ? "#fca5a5" : "#86efac"
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
        }

        Item { Layout.fillHeight: true }
    }

    Connections {
        target: bridge

        function onSyncCompleted(accounts, channels) {
            let parts = []
            if (channels > 0) parts.push(root.countText(channels, "channel"))
            if (accounts > 0) parts.push(root.countText(accounts, "account"))
            root.failed = false
            root.result = parts.length > 0 ? "Added " + parts.join(" and ") + "."
                                           : "Everything was already on this phone."
        }

        function onSyncFailed(error) {
            root.failed = true
            root.result = error
        }
    }
}
