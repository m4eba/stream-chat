import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    height: 48
    color: "#18181b"

    signal menuClicked()
    signal settingsClicked()

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 8

        // Menu button (opens sidebar)
        ToolButton {
            icon.source: "qrc:/icons/menu.svg"
            icon.color: "#efeff1"
            icon.width: 24
            icon.height: 24
            onClicked: root.menuClicked()
        }

        // App title
        Label {
            text: "StreamChat"
            font.pixelSize: 18
            font.bold: true
            color: "#efeff1"
            Layout.fillWidth: true
        }

        // Settings button
        ToolButton {
            icon.source: "qrc:/icons/settings.svg"
            icon.color: "#efeff1"
            icon.width: 24
            icon.height: 24
            onClicked: root.settingsClicked()
        }
    }

    // Bottom border
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: "#2f2f33"
    }
}
