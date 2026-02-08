import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    signal swipeLeft()
    signal swipeRight()
    signal swipeDownFromTop()

    property int currentTabId: bridge.currentTabId

    // For now, just show a single chat pane
    // TODO: Implement proper split tree rendering
    ChatPane {
        anchors.fill: parent
        tabId: currentTabId
        visible: currentTabId >= 0
    }

    // Empty state
    Label {
        visible: currentTabId < 0
        anchors.centerIn: parent
        text: "Select a channel"
        color: "#71717a"
        font.pixelSize: 16
    }

    // Swipe gesture detection for fullscreen mode
    property real startX: 0
    property real startY: 0

    MouseArea {
        anchors.fill: parent
        anchors.topMargin: 0
        propagateComposedEvents: true
        enabled: bridge.fullscreenMode

        onPressed: (mouse) => {
            startX = mouse.x
            startY = mouse.y
            mouse.accepted = false
        }

        onReleased: (mouse) => {
            let dx = mouse.x - startX
            let dy = mouse.y - startY

            // Horizontal swipe - change tabs
            if (Math.abs(dx) > Math.abs(dy) && Math.abs(dx) > 80) {
                if (dx > 0) {
                    root.swipeRight()
                } else {
                    root.swipeLeft()
                }
            }

            // Swipe down from top edge - exit fullscreen
            if (startY < 50 && dy > 60) {
                root.swipeDownFromTop()
            }

            mouse.accepted = false
        }
    }
}
