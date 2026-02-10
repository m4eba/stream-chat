import QtQuick
import QtQuick.Controls
import StreamChat

Rectangle {
    id: root
    height: 44
    color: "#18181b"

    // Properties passed from parent
    property var tabs: []
    property int currentTabId: -1

    // Signals
    signal swipeDown()
    signal swipeUp()
    signal tabSelected(int tabId)
    signal tabClosed(int tabId)

    // Scroll to current tab when it changes
    onCurrentTabIdChanged: scrollTimer.restart()
    onTabsChanged: scrollTimer.restart()

    Timer {
        id: scrollTimer
        interval: 50
        onTriggered: scrollToCurrentTab()
    }

    function scrollToCurrentTab() {
        if (currentTabId < 0 || !tabs || tabs.length === 0) return

        // Find the index of the current tab
        var tabIndex = -1
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === currentTabId) {
                tabIndex = i
                break
            }
        }
        if (tabIndex < 0) return

        // Get the tab item from the repeater
        var tabItem = tabRepeater.itemAt(tabIndex)
        if (!tabItem) return

        // Calculate position to scroll to (center the tab if possible)
        var tabX = tabItem.x
        var tabWidth = tabItem.width
        var viewWidth = flickable.width
        var contentWidth = flickable.contentWidth
        var targetX = tabX - (viewWidth - tabWidth) / 2

        // Clamp to valid scroll range
        targetX = Math.max(0, Math.min(targetX, contentWidth - viewWidth))

        // Scroll to position
        flickable.contentX = targetX
    }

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
                id: tabRepeater
                model: root.tabs

                onCountChanged: scrollTimer.restart()

                TabItem {
                    text: modelData.displayName || "Chat"
                    isActive: modelData.id === root.currentTabId
                    isLive: modelData.isLive || false
                    platform: modelData.platform || "twitch"

                    onClicked: root.tabSelected(modelData.id)
                    onCloseClicked: root.tabClosed(modelData.id)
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

        onPressed: function(mouse) {
            startY = mouse.y
            mouse.accepted = false
        }

        onReleased: function(mouse) {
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
