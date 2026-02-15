import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat
import "components"
import "pages"

ApplicationWindow {
    id: root
    visible: true
    width: 400
    height: 800
    title: "StreamChat"
    color: "#0e0e10"

    property bool fullscreenMode: Bridge.fullscreenMode
    property var currentTab: Bridge.tabCount > 0 ? Bridge.tabs[findTabIndex(Bridge.currentTabId)] : null

    // Global drag state
    property bool isTabDragging: false
    property int draggingTabId: -1
    property string draggingTabText: ""

    function findTabIndex(tabId) {
        var tabs = Bridge.tabs
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === tabId) return i
        }
        return 0
    }

    function findTabById(tabId) {
        var tabs = Bridge.tabs
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === tabId) return tabs[i]
        }
        return null
    }

    // Update split container when current tab changes
    onCurrentTabChanged: {
        if (currentTab && splitContainer.panes.length === 0) {
            splitContainer.setFromTab(currentTab)
        } else if (currentTab && splitContainer.panes.length === 1) {
            // Single pane mode - update to current tab
            splitContainer.setFromTab(currentTab)
        }
        // If multiple panes, don't auto-switch (user has split view)
    }

    // Main layout
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top bar (hideable in fullscreen)
        TopBar {
            id: topBar
            Layout.fillWidth: true
            visible: !fullscreenMode
            Layout.preferredHeight: visible ? 48 : 0

            onMenuClicked: channelDrawer.open()
            onSettingsClicked: settingsDrawer.open()
        }

        // Tab strip (hideable in fullscreen) - expands to grid on swipe down
        TabStrip {
            id: tabStrip
            Layout.fillWidth: true
            Layout.preferredHeight: expanded ? expandedHeight : collapsedHeight
            visible: !fullscreenMode && Bridge.tabCount > 0

            tabs: Bridge.tabs
            currentTabId: Bridge.currentTabId

            onTabSelected: function(tabId) {
                Bridge.switchToTab(tabId)
                // Update split container to show selected tab
                var tabData = root.findTabById(tabId)
                if (tabData && splitContainer.panes.length <= 1) {
                    splitContainer.setFromTab(tabData)
                }
            }
            onTabClosed: function(tabId) {
                Bridge.closeTab(tabId)
            }
            onTabMoved: function(tabId, newIndex) {
                Bridge.moveTab(tabId, newIndex)
            }
            onTabDroppedForSplit: function(tabId, direction) {
                console.log("Tab dropped for split: " + tabId + " direction: " + direction)
            }
            onDragStarted: function(tabId, tabText, globalX, globalY) {
                root.isTabDragging = true
                root.draggingTabId = tabId
                root.draggingTabText = tabText
                var localPos = dragOverlay.mapFromGlobal(globalX, globalY)
                dragOverlay.ghostX = localPos.x
                dragOverlay.ghostY = localPos.y
                console.log("Drag started at: " + localPos.x + ", " + localPos.y)
            }
            onDragPositionChanged: function(globalX, globalY) {
                if (root.isTabDragging) {
                    var localPos = dragOverlay.mapFromGlobal(globalX, globalY)
                    dragOverlay.ghostX = localPos.x
                    dragOverlay.ghostY = localPos.y
                }
            }
            onDragEnded: {
                if (root.isTabDragging) {
                    var tabId = root.draggingTabId
                    if (dragOverlay.inContentArea) {
                        var tabData = root.findTabById(tabId)
                        if (tabData) {
                            console.log("Tab dropped in content area: " + tabId + " - adding to split")
                            splitContainer.addPane(tabData)
                        }
                    } else {
                        var dropIndex = tabStrip.findDropIndex(dragOverlay.ghostX, dragOverlay.ghostY - tabStrip.y)
                        console.log("Tab reorder: " + tabId + " to index " + dropIndex)
                        Qt.callLater(function() {
                            Bridge.moveTab(tabId, dropIndex)
                        })
                    }
                }
                root.isTabDragging = false
                root.draggingTabId = -1
                root.draggingTabText = ""
            }
            onSwipeUp: Bridge.fullscreenMode = true
        }

        // Main content area - Split container for multiple chat panes
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            SplitContainer {
                id: splitContainer
                anchors.fill: parent
                visible: Bridge.tabCount > 0

                onPlayVideo: function(platform, channelLogin, displayName) {
                    videoDrawer.videoPlatform = platform
                    videoDrawer.videoChannelId = channelLogin  // Login name for video API
                    videoDrawer.videoChannelName = displayName
                    videoDrawer.open()
                }
            }

            // Empty state when no tabs
            ColumnLayout {
                anchors.centerIn: parent
                spacing: 16
                visible: Bridge.tabCount === 0

                Label {
                    text: "No chats open"
                    font.pixelSize: 18
                    color: "#71717a"
                    Layout.alignment: Qt.AlignHCenter
                }

                Button {
                    text: "Open Channel"
                    Layout.alignment: Qt.AlignHCenter
                    background: Rectangle { color: "#9147ff"; radius: 4 }
                    contentItem: Text {
                        text: parent.text
                        font: parent.font
                        color: "white"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: channelDrawer.open()
                }
            }
        }

        // Chat input bar (only show when tab is open)
        ChatInputBar {
            id: inputBar
            Layout.fillWidth: true
            visible: Bridge.tabCount > 0

            tabId: Bridge.currentTabId

            onSendMessage: function(message) {
                Bridge.sendMessage(Bridge.currentTabId, message)
            }

            onEmotePickerRequested: emotePickerDrawer.open()
        }
    }

    // Full-screen drag overlay - handles ALL drag tracking
    Item {
        id: dragOverlay
        anchors.fill: parent
        visible: root.isTabDragging
        z: 1000

        property real ghostX: 0
        property real ghostY: 0
        property bool inContentArea: ghostY > tabStrip.y + tabStrip.height + 20

        // Semi-transparent background for content drop zone
        Rectangle {
            x: 0
            y: tabStrip.visible ? tabStrip.y + tabStrip.height : topBar.y + topBar.height
            width: parent.width
            height: parent.height - y - (inputBar.visible ? inputBar.height : 0)
            color: dragOverlay.inContentArea ? "#409147ff" : "#200e0e10"
            border.color: dragOverlay.inContentArea ? "#9147ff" : "transparent"
            border.width: 2

            Label {
                anchors.centerIn: parent
                text: dragOverlay.inContentArea ? "Drop to add split" : "Drop here to split chat"
                color: dragOverlay.inContentArea ? "white" : "#9147ff"
                font.pixelSize: 16
                font.bold: dragOverlay.inContentArea
            }
        }

        // Drop indicator for tab reordering
        Rectangle {
            id: tabDropIndicator
            width: 4
            height: 28
            radius: 2
            color: "#9147ff"
            visible: !dragOverlay.inContentArea && root.isTabDragging
            y: tabStrip.y + tabStrip.findDropIndicatorY(dragOverlay.ghostX, dragOverlay.ghostY - tabStrip.y)
            x: tabStrip.findDropIndicatorX(dragOverlay.ghostX, dragOverlay.ghostY - tabStrip.y)
        }

        // Drag ghost (preview) that follows finger
        Rectangle {
            id: dragGhost
            width: 120
            height: 32
            radius: 4
            color: "#9147ff"
            x: dragOverlay.ghostX - width / 2
            y: dragOverlay.ghostY - height / 2

            Label {
                anchors.centerIn: parent
                text: root.draggingTabText
                color: "white"
                font.pixelSize: 13
                elide: Text.ElideRight
                width: parent.width - 16
                horizontalAlignment: Text.AlignHCenter
            }
        }

        // Note: Touch tracking is handled by TabItem's MouseArea
        // which emits dragPositionChanged signals that update ghostX/ghostY
    }

    // Channel list drawer (left side)
    Drawer {
        id: channelDrawer
        width: Math.min(root.width * 0.85, 320)
        height: root.height
        edge: Qt.LeftEdge

        background: Rectangle {
            color: "#18181b"
        }

        ChannelList {
            anchors.fill: parent
            model: channelModel

            onChannelSelected: function(platform, channelId, displayName) {
                Bridge.openChannel(platform, channelId, displayName)
                channelDrawer.close()
            }
        }
    }

    // Settings drawer (right side)
    Drawer {
        id: settingsDrawer
        width: Math.min(root.width * 0.85, 320)
        height: root.height
        edge: Qt.RightEdge

        background: Rectangle {
            color: "#18181b"
        }

        SettingsPage {
            anchors.fill: parent
            onCloseRequested: settingsDrawer.close()
        }
    }

    // Emote picker drawer (bottom)
    Drawer {
        id: emotePickerDrawer
        width: root.width
        height: root.height * 0.5
        edge: Qt.BottomEdge

        background: Rectangle {
            color: "#18181b"
            radius: 16

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: parent.radius
                color: parent.color
            }
        }

        EmotePicker {
            anchors.fill: parent
            channelId: currentTab ? currentTab.channelId : ""

            onEmoteSelected: function(emoteName) {
                inputBar.insertEmote(emoteName)
                emotePickerDrawer.close()
            }
        }
    }

    // Video player drawer (bottom, covers most of screen)
    Drawer {
        id: videoDrawer
        width: root.width
        height: root.height * 0.7
        edge: Qt.BottomEdge

        property string videoPlatform: ""
        property string videoChannelId: ""
        property string videoChannelName: ""

        background: Rectangle {
            color: "#000000"
            radius: 16

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: parent.radius
                color: parent.color
            }
        }

        VideoPane {
            anchors.fill: parent
            platform: videoDrawer.videoPlatform
            channelId: videoDrawer.videoChannelId
            onCloseRequested: videoDrawer.close()
        }

        onClosed: {
            // Stop video when drawer closes
            videoPlatform = ""
            videoChannelId = ""
        }
    }

    // Fullscreen swipe down handler
    MouseArea {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 30
        visible: fullscreenMode
        propagateComposedEvents: true

        property real startY: 0

        onPressed: function(mouse) {
            startY = mouse.y
            mouse.accepted = false
        }
        onPositionChanged: function(mouse) {
            if (mouse.y - startY > 50) {
                Bridge.fullscreenMode = false
            }
        }
    }

    // Handle back button on Android
    onClosing: function(close) {
        if (videoDrawer.opened) {
            videoDrawer.close()
            close.accepted = false
        } else if (tabStrip.expanded) {
            tabStrip.expanded = false
            close.accepted = false
        } else if (channelDrawer.opened) {
            channelDrawer.close()
            close.accepted = false
        } else if (settingsDrawer.opened) {
            settingsDrawer.close()
            close.accepted = false
        } else if (fullscreenMode) {
            Bridge.fullscreenMode = false
            close.accepted = false
        }
    }

    Component.onCompleted: {
        console.log("StreamChat Mobile app started")
        // Initialize split container with current tab if any
        if (currentTab) {
            splitContainer.setFromTab(currentTab)
        }
    }
}
