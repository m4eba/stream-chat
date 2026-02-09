import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Rectangle {
    id: root
    height: 32
    color: "#18181b"

    property int tabId: -1
    property bool isVideoPane: false
    property string channelName: ""

    signal closeClicked()
    signal videoClicked()
    signal pipClicked()

    // Get tab info
    property var tabInfo: {
        let tabs = bridge.tabs
        for (let i = 0; i < tabs.length; i++) {
            if (tabs[i].id === tabId) {
                return tabs[i]
            }
        }
        return null
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 4
        spacing: 4

        // Channel name (drag handle for move mode)
        Label {
            text: tabInfo ? tabInfo.displayName : channelName
            font.pixelSize: 13
            color: "#efeff1"
            elide: Text.ElideRight
            Layout.fillWidth: true

            MouseArea {
                anchors.fill: parent
                property real pressTime: 0

                onPressed: pressTime = Date.now()
                onPressAndHold: {
                    // 3 second hold for move mode
                    if (Date.now() - pressTime >= 3000) {
                        // TODO: Enter move mode
                    }
                }
            }
        }

        // Live indicator
        Rectangle {
            visible: tabInfo && tabInfo.isLive
            width: 6
            height: 6
            radius: 3
            color: "#eb0400"
        }

        // Video button (only for chat panes with live channels)
        ToolButton {
            visible: !isVideoPane && tabInfo && tabInfo.isLive
            width: 28
            height: 28
            padding: 0

            contentItem: Label {
                text: "\u25B6"
                font.pixelSize: 14
                color: "#efeff1"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#3f3f46" : "transparent"
                radius: 4
            }

            onClicked: root.videoClicked()

            ToolTip.visible: hovered
            ToolTip.text: "Add video"
        }

        // PiP button (only for video panes)
        ToolButton {
            visible: isVideoPane
            width: 28
            height: 28
            padding: 0

            contentItem: Label {
                text: "\u2750"  // Picture frame symbol
                font.pixelSize: 14
                color: "#efeff1"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#3f3f46" : "transparent"
                radius: 4
            }

            onClicked: root.pipClicked()

            ToolTip.visible: hovered
            ToolTip.text: "Picture-in-Picture"
        }

        // Close button
        ToolButton {
            width: 28
            height: 28
            padding: 0

            contentItem: Label {
                text: "\u00D7"
                font.pixelSize: 18
                color: "#adadb8"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#53535f" : "transparent"
                radius: 4
            }

            onClicked: root.closeClicked()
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
