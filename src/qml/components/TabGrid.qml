import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    signal tabSelected(int tabId)
    signal swipeUp()

    // Handle header
    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 48
        color: "transparent"

        // Drag handle
        Rectangle {
            anchors.centerIn: parent
            width: 40
            height: 4
            radius: 2
            color: "#53535f"
        }

        Label {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: "All Tabs (" + Bridge.tabCount + ")"
            font.pixelSize: 16
            font.bold: true
            color: "#efeff1"
        }
    }

    // Tab grid
    GridView {
        id: gridView
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8

        cellWidth: width / 3
        cellHeight: 80
        clip: true

        model: Bridge.tabs

        delegate: Item {
            width: gridView.cellWidth
            height: gridView.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                color: modelData.id === Bridge.currentTabId ? "#3f3f46" : "#27272a"
                radius: 8

                Column {
                    anchors.centerIn: parent
                    spacing: 4

                    // Live indicator
                    Rectangle {
                        visible: modelData.isLive
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 8
                        height: 8
                        radius: 4
                        color: "#eb0400"
                    }

                    // Channel name
                    Label {
                        text: modelData.displayName
                        font.pixelSize: 12
                        color: "#efeff1"
                        width: gridView.cellWidth - 24
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                    }

                    // Platform
                    Label {
                        text: modelData.platform
                        font.pixelSize: 10
                        color: "#71717a"
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: root.tabSelected(modelData.id)
                }
            }
        }
    }

    // Swipe gesture
    property real startY: 0

    MouseArea {
        anchors.fill: header
        propagateComposedEvents: true

        onPressed: (mouse) => {
            startY = mouse.y
        }

        onReleased: (mouse) => {
            if (mouse.y - startY < -30) {
                root.swipeUp()
            }
        }
    }
}
