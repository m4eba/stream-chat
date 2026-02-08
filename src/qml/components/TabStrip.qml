import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import StreamChat

Rectangle {
    id: root
    height: 44
    color: "#18181b"

    signal swipeDown()
    signal swipeUp()

    property int currentTabId: bridge.currentTabId

    // Swipe gesture detection
    property real startY: 0

    Flickable {
        id: flickable
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        contentWidth: tabRow.width
        flickableDirection: Flickable.HorizontalFlick
        clip: true

        Row {
            id: tabRow
            spacing: 4
            height: parent.height

            Repeater {
                model: bridge.tabs

                TabItem {
                    text: modelData.displayName
                    isActive: modelData.id === currentTabId
                    isLive: modelData.isLive
                    platform: modelData.platform

                    onClicked: bridge.switchToTab(modelData.id)
                    onCloseClicked: bridge.closeTab(modelData.id)
                    onLongPressed: {
                        // Enter move mode after 3 second hold
                        // TODO: Implement tab move mode
                    }
                }
            }
        }
    }

    // Swipe gesture area
    MouseArea {
        anchors.fill: parent
        propagateComposedEvents: true

        onPressed: (mouse) => {
            startY = mouse.y
            mouse.accepted = false
        }

        onReleased: (mouse) => {
            let dy = mouse.y - startY
            if (dy > 30) {
                root.swipeDown()
            } else if (dy < -30) {
                root.swipeUp()
            }
            mouse.accepted = false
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
