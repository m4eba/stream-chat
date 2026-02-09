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

        // Platform icon (optional)
        // Image {
        //     visible: platform !== ""
        //     source: "qrc:/icons/platform_" + platform + ".svg"
        //     width: 14
        //     height: 14
        // }

        // Tab name
        Label {
            text: root.text
            font.pixelSize: 13
            color: isActive ? "#efeff1" : "#adadb8"
            elide: Text.ElideRight
            Layout.maximumWidth: 100
        }

        // Close button (only on active tab)
        ToolButton {
            visible: isActive
            width: 20
            height: 20
            padding: 0

            contentItem: Text {
                text: "\u00D7"
                font.pixelSize: 16
                color: "#adadb8"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#53535f" : "transparent"
                radius: 2
            }

            onClicked: root.closeClicked()
        }
    }

    MouseArea {
        anchors.fill: parent
        propagateComposedEvents: true

        onClicked: root.clicked()
        onPressAndHold: root.longPressed()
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
