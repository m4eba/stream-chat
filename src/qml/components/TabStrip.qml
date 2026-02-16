import QtQuick
import QtQuick.Controls
import StreamChat

Rectangle {
    id: root
    color: "#18181b"

    // Expanded state - grid vs single row
    property bool expanded: false

    // Grid layout calculations
    property int columnsCount: 3
    property int rowsCount: Math.max(1, Math.ceil(tabs.length / columnsCount))
    property int tabHeight: 36

    // Calculate height based on state
    property int collapsedHeight: 44
    property int expandedHeight: Math.max(collapsedHeight, rowsCount * (tabHeight + 4) + 8)
    height: expanded ? expandedHeight : collapsedHeight

    Behavior on height {
        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
    }

    // Properties passed from parent
    property var tabs: []
    property int currentTabId: -1

    // Drag state
    property bool isDragging: false
    property int draggingTabId: -1
    property string draggingTabText: ""

    // Swipe tracking
    property real swipeStartX: 0
    property real swipeStartY: 0

    // Signals
    signal swipeUp()
    signal tabSelected(int tabId)
    signal tabClosed(int tabId)
    signal tabMoved(int tabId, int newIndex)
    signal tabDroppedForSplit(int tabId, string direction)
    signal dragStarted(int tabId, string tabText, real globalX, real globalY)
    signal dragPositionChanged(real globalX, real globalY)
    signal dragEnded()

    // Scroll to current tab when it changes (only in collapsed mode)
    onCurrentTabIdChanged: if (!expanded) scrollTimer.restart()
    onTabsChanged: if (!expanded) scrollTimer.restart()

    Timer {
        id: scrollTimer
        interval: 50
        onTriggered: scrollToCurrentTab()
    }

    function scrollToCurrentTab() {
        if (expanded || currentTabId < 0 || !tabs || tabs.length === 0) return

        var tabIndex = -1
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === currentTabId) {
                tabIndex = i
                break
            }
        }
        if (tabIndex < 0) return

        var tabItem = rowRepeater.itemAt(tabIndex)
        if (!tabItem) return

        var tabX = tabItem.x
        var tabWidth = tabItem.width
        var viewWidth = flickable.width
        var contentWidth = flickable.contentWidth
        var targetX = tabX - (viewWidth - tabWidth) / 2
        targetX = Math.max(0, Math.min(targetX, contentWidth - viewWidth))
        flickable.contentX = targetX
    }

    // Handle vertical swipes on empty areas
    function handleSwipe(startY, endY) {
        var dy = endY - startY
        if (Math.abs(dy) > 30) {
            if (dy > 0) {
                root.expanded = true
            } else {
                if (root.expanded) {
                    root.expanded = false
                } else {
                    root.swipeUp()
                }
            }
            return true
        }
        return false
    }

    // Collapsed mode - horizontal scrollable row
    Flickable {
        id: flickable
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        anchors.topMargin: 4
        anchors.bottomMargin: 4
        contentWidth: tabRow.width
        flickableDirection: Flickable.HorizontalFlick
        clip: true
        visible: !root.expanded
        interactive: !root.isDragging
        pressDelay: 100  // Allow children to receive press events before stealing for scroll

        Row {
            id: tabRow
            spacing: 4
            height: parent.height

            Repeater {
                id: rowRepeater
                model: root.tabs

                TabItem {
                    height: root.tabHeight
                    text: modelData.displayName || "Chat"
                    isActive: modelData.id === root.currentTabId
                    isLive: modelData.isLive || false
                    platform: modelData.platform || "twitch"
                    tabId: modelData.id
                    isDragging: root.draggingTabId === modelData.id
                    channelId: modelData.channelId || ""
                    channelName: modelData.channelName || modelData.channelId || ""
                    accountId: modelData.accountId || 0

                    onClicked: root.tabSelected(modelData.id)
                    onCloseClicked: root.tabClosed(modelData.id)
                    onDragStarted: function(tabId, text, globalX, globalY) {
                        root.startDrag(tabId, text, globalX, globalY)
                    }
                    onDragPositionChanged: function(globalX, globalY) {
                        root.dragPositionChanged(globalX, globalY)
                    }
                    onDragEnded: root.endDrag()
                    onSwipeDown: root.expanded = true
                    onSwipeUp: {
                        if (root.expanded) {
                            root.expanded = false
                        } else {
                            root.swipeUp()
                        }
                    }
                }
            }
        }

        // Swipe detection on flickable background
        MouseArea {
            anchors.fill: parent
            z: -1  // Behind tabs
            onPressed: function(mouse) {
                root.swipeStartY = mouse.y
            }
            onReleased: function(mouse) {
                root.handleSwipe(root.swipeStartY, mouse.y)
            }
        }
    }

    // Expanded mode - grid view
    Item {
        id: gridContainer
        anchors.fill: parent
        anchors.margins: 4
        visible: root.expanded
        clip: true

        // Grid using Flow
        Flow {
            id: gridFlow
            width: parent.width
            spacing: 4

            Repeater {
                id: gridRepeater
                model: root.tabs

                TabItem {
                    height: root.tabHeight
                    text: modelData.displayName || "Chat"
                    isActive: modelData.id === root.currentTabId
                    isLive: modelData.isLive || false
                    platform: modelData.platform || "twitch"
                    tabId: modelData.id
                    isDragging: root.draggingTabId === modelData.id
                    channelId: modelData.channelId || ""
                    channelName: modelData.channelName || modelData.channelId || ""
                    accountId: modelData.accountId || 0

                    onClicked: {
                        root.tabSelected(modelData.id)
                        root.expanded = false
                    }
                    onCloseClicked: root.tabClosed(modelData.id)
                    onDragStarted: function(tabId, text, globalX, globalY) {
                        root.startDrag(tabId, text, globalX, globalY)
                    }
                    onDragPositionChanged: function(globalX, globalY) {
                        root.dragPositionChanged(globalX, globalY)
                    }
                    onDragEnded: root.endDrag()
                    onSwipeDown: root.expanded = true
                    onSwipeUp: root.expanded = false
                }
            }
        }

        // Swipe detection on grid background
        MouseArea {
            anchors.fill: parent
            z: -1  // Behind tabs
            onPressed: function(mouse) {
                root.swipeStartY = mouse.y
            }
            onReleased: function(mouse) {
                root.handleSwipe(root.swipeStartY, mouse.y)
            }
        }
    }

    // Bottom border
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: "#2f2f33"
    }

    // Drag functions
    function startDrag(tabId, text, globalX, globalY) {
        root.isDragging = true
        root.draggingTabId = tabId
        root.draggingTabText = text
        flickable.interactive = false
        console.log("Started dragging tab: " + tabId + " - " + text)
        root.dragStarted(tabId, text, globalX, globalY)
    }

    function endDrag() {
        root.isDragging = false
        root.draggingTabId = -1
        root.draggingTabText = ""
        flickable.interactive = true
        root.dragEnded()
    }

    function findDropIndex(x, y) {
        if (root.expanded) {
            // Grid mode - find by x,y position
            var dropIndex = 0
            for (var i = 0; i < gridRepeater.count; i++) {
                var item = gridRepeater.itemAt(i)
                if (item) {
                    var itemPos = item.mapToItem(gridContainer, 0, 0)
                    var itemCenterX = itemPos.x + item.width / 2
                    var itemCenterY = itemPos.y + item.height / 2
                    // Check if drag position is past this item
                    if (y > itemCenterY || (y > itemPos.y && x > itemCenterX)) {
                        dropIndex = i + 1
                    }
                }
            }
            return dropIndex
        } else {
            // Row mode
            var adjustedX = x + flickable.contentX - 4
            var dropIndex = 0
            for (var i = 0; i < rowRepeater.count; i++) {
                var item = rowRepeater.itemAt(i)
                if (item) {
                    var itemCenter = item.x + item.width / 2
                    if (adjustedX > itemCenter) {
                        dropIndex = i + 1
                    }
                }
            }
            return dropIndex
        }
    }

    function findDropIndicatorX(x, y) {
        var dropIndex = findDropIndex(x, y)

        if (root.expanded) {
            // Grid mode
            if (dropIndex < gridRepeater.count) {
                var targetItem = gridRepeater.itemAt(dropIndex)
                if (targetItem) {
                    var pos = targetItem.mapToItem(root, 0, 0)
                    return pos.x
                }
            } else if (gridRepeater.count > 0) {
                var lastItem = gridRepeater.itemAt(gridRepeater.count - 1)
                if (lastItem) {
                    var pos = lastItem.mapToItem(root, 0, 0)
                    return pos.x + lastItem.width + 4
                }
            }
            return 4
        } else {
            // Row mode
            var adjustedX = x + flickable.contentX - 4

            if (dropIndex < rowRepeater.count) {
                var targetItem = rowRepeater.itemAt(dropIndex)
                if (targetItem) {
                    return targetItem.x + 4 - flickable.contentX
                }
            } else if (rowRepeater.count > 0) {
                var lastItem = rowRepeater.itemAt(rowRepeater.count - 1)
                if (lastItem) {
                    return lastItem.x + lastItem.width + 4 - flickable.contentX + 4
                }
            }
            return 4
        }
    }

    function findDropIndicatorY(x, y) {
        if (root.expanded) {
            var dropIndex = findDropIndex(x, y)
            if (dropIndex < gridRepeater.count) {
                var targetItem = gridRepeater.itemAt(dropIndex)
                if (targetItem) {
                    var pos = targetItem.mapToItem(root, 0, 0)
                    return pos.y
                }
            } else if (gridRepeater.count > 0) {
                var lastItem = gridRepeater.itemAt(gridRepeater.count - 1)
                if (lastItem) {
                    var pos = lastItem.mapToItem(root, 0, 0)
                    return pos.y
                }
            }
            return 4
        } else {
            return 8  // Fixed Y for row mode
        }
    }
}
