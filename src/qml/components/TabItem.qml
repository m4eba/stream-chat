import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts

Rectangle {
    id: root
    width: Math.min(contentRow.width + 24, 160)
    height: 36

    property string text: ""
    property bool isActive: false
    property bool isLive: false
    property string platform: "twitch"

    signal clicked()
    signal closeClicked()
    signal longPressed()

    color: isActive ? "#2f2f33" : "transparent"
    radius: 4

    // Tab click area (excludes close button)
    MouseArea {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: closeBtn.visible ? closeBtn.left : parent.right
        anchors.rightMargin: closeBtn.visible ? 4 : 0

        onClicked: root.clicked()
        onPressAndHold: root.longPressed()
    }

    RowLayout {
        id: contentRow
        anchors.centerIn: parent
        spacing: 6

        // Live indicator
        Rectangle {
            visible: isLive
            width: 6
            height: 6
            radius: 3
            color: "#eb0400"
        }

        // Tab name
        Label {
            text: root.text
            font.pixelSize: 13
            color: isActive ? "#efeff1" : "#adadb8"
            elide: Text.ElideRight
            Layout.maximumWidth: 100
        }

        // Close button (only on active tab)
        Rectangle {
            id: closeBtn
            visible: isActive
            width: 20
            height: 20
            color: closeBtnArea.pressed ? "#53535f" : (closeBtnArea.containsMouse ? "#43434f" : "transparent")
            radius: 2

            Text {
                anchors.centerIn: parent
                text: "\u00D7"
                font.pixelSize: 16
                color: "#adadb8"
            }

            MouseArea {
                id: closeBtnArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: root.closeClicked()
            }
        }
    }

    // Active indicator
    Rectangle {
        visible: isActive
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 8
        height: 2
        color: "#9147ff"
        radius: 1
    }
}
