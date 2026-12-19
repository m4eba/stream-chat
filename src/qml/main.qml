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
    property bool splitContainerReady: false  // Prevents early switchToTab calls
    property bool anyDrawerOpen: channelDrawer.opened || settingsDrawer.opened || emotePickerDrawer.opened || videoDrawer.opened

    // Height of the window that is under the keyboard. Since Android 15 the window
    // keeps its size, before that Android made it smaller. Qt has device pixels here.
    readonly property real keyboardHeight: Qt.inputMethod.visible
        ? Math.max(0, height - Qt.inputMethod.keyboardRectangle.y / Screen.devicePixelRatio) : 0

    // The content ends above the navigation bar, which the keyboard covers as well
    readonly property real coveredContentHeight: Math.max(0, keyboardHeight
        - (height - contentItem.y - contentItem.height))

    // Without tabs there is nothing to swipe
    readonly property bool showHeaders: !(fullscreenMode && Bridge.tabCount > 0)
    property bool roomForBars: showHeaders && !splitContainer.tight

    // Global drag state
    property bool isTabDragging: false
    property int draggingTabId: -1
    property string draggingTabText: ""
    property var draggingTabData: null  // Full tab data for drop handling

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
        if (currentTab && splitContainerReady) {
            splitContainer.switchToTab(currentTab.id, currentTab)
        }
    }

    // Main layout
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top bar and tabs, which slide up and out of the way
        Item {
            property real shown: roomForBars ? 1 : 0

            Layout.fillWidth: true
            Layout.preferredHeight: barColumn.height * shown
            visible: shown > 0
            clip: true

            Behavior on shown {
                NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
            }

            Column {
                id: barColumn
                width: parent.width
                anchors.bottom: parent.bottom

                TopBar {
                    width: parent.width

                    onMenuClicked: channelDrawer.open()
                    onSettingsClicked: settingsDrawer.open()
                }

                // Expands to a grid on swipe down
                TabStrip {
                    id: tabStrip
                    width: parent.width
                    visible: Bridge.tabCount > 0

                    tabs: Bridge.tabs
                    currentTabId: Bridge.currentTabId

                    onTabSelected: function(tabId) {
                        Bridge.switchToTab(tabId)
                        // Split container update is handled by onCurrentTabChanged
                    }
                    onTabClosed: function(tabId) {
                        splitContainer.removeTabTree(tabId)
                        Bridge.closeTab(tabId)
                    }
                    onTabMoved: function(tabId, newIndex) {
                        Bridge.moveTab(tabId, newIndex)
                    }
                    onTabDroppedForSplit: function(tabId, direction) {
                        console.log("Tab dropped for split: " + tabId + " direction: " + direction)
                    }
                    onDragStarted: function(tabId, tabText, globalX, globalY) {
                        // Set all data BEFORE isTabDragging
                        root.draggingTabId = tabId
                        root.draggingTabText = tabText
                        root.draggingTabData = root.findTabById(tabId)
                        var localPos = dragOverlay.mapFromGlobal(globalX, globalY)
                        dragOverlay.ghostX = localPos.x
                        dragOverlay.ghostY = localPos.y

                        // Pass tab data AND its split tree to splitContainer
                        var tabData = root.draggingTabData
                        if (tabData) {
                            // Get the split tree for this tab (if it has one)
                            var tabTree = splitContainer.getTabTree(tabId)
                            splitContainer.setTabDragData({
                                tabId: tabId,
                                displayName: tabData.displayName || tabText,
                                platform: tabData.platform || "twitch",
                                channelId: tabData.channelId || "",
                                channelName: tabData.channelName || tabData.channelId || "",
                                isLive: tabData.isLive || false,
                                accountId: tabData.accountId || 0,
                                splitTree: tabTree  // Include the tab's split tree
                            })
                        }

                        // Now activate dragging
                        root.isTabDragging = true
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
                            // Complete the Qt Quick drag operation - this triggers DropArea.onDropped
                            dragGhost.Drag.drop()

                            // Only handle tab bar reordering here - content area drops are
                            // handled by Qt Quick DropArea in SplitNodeView.qml
                            if (!dragOverlay.inContentArea) {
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
                        root.draggingTabData = null
                        splitContainer.clearTabDragData()
                    }
                    onSwipeUp: Bridge.fullscreenMode = true
                }
            }
        }

        // Main content area - Split container for multiple chat panes
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            SplitContainer {
                id: splitContainer
                anchors.fill: parent
                anchors.bottomMargin: messageBoxColumn ? 0 : coveredHeight
                visible: Bridge.tabCount > 0
                hideVideoTextures: root.anyDrawerOpen
                showHeaders: root.showHeaders
                messageBoxHeight: inputBar.visible ? inputBar.height : 0
                keyboardHeight: root.coveredContentHeight
                typing: inputBar.writing && Qt.inputMethod.visible

                onSwiped: (up) => Bridge.fullscreenMode = up

                onReplyRequested: (messageId, author) => inputBar.startReply(messageId, author)

                onWriteRequested: function(connectionKey) {
                    if (inputBar.writing && inputBar.connectionKey === connectionKey) {
                        inputBar.stopWriting()
                    } else {
                        selectedChatKey = connectionKey
                        inputBar.write()
                    }
                }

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

            // Message box for the selected chat, in landscape only while writing
            ChatInputBar {
                id: inputBar

                readonly property var chat: splitContainer.selectedChat

                // Null if the box goes below everything
                readonly property var column: splitContainer.messageBoxColumn

                anchors.bottom: parent.bottom
                anchors.bottomMargin: root.coveredContentHeight
                x: column ? column.x : 0
                width: column ? column.width : parent.width
                visible: Bridge.tabCount > 0 && chat !== null && (!splitContainer.isLandscape || writing)

                connectionKey: chat ? chat.connectionKey : ""
                chatName: chat ? chat.displayName + " (" + chat.platform.charAt(0).toUpperCase() + chat.platform.slice(1) + ")" : ""
                canSend: chat !== null && Bridge.loggedInPlatforms.includes(chat.platform)
                pickingEmote: emotePickerDrawer.visible

                onSendMessage: (message) => Bridge.sendMessage(connectionKey, message)
                onSendReply: (messageId, message) => Bridge.sendReply(connectionKey, messageId, message)

                onEmotePickerRequested: emotePickerDrawer.open()
            }
        }
    }

    // Tab drag overlay - ONLY shows tab bar reorder indicator and ghost
    // Content area zone detection is handled by DropZoneOverlay in SplitNodeView
    Item {
        id: dragOverlay
        anchors.fill: parent
        visible: root.isTabDragging
        z: 1000
        // CRITICAL: Don't intercept events - let them pass through to DropAreas
        enabled: false

        property real ghostX: 0
        property real ghostY: 0
        property bool inContentArea: ghostY > tabStrip.y + tabStrip.height + 20

        // Drop indicator for tab reordering (only in tab bar area)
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

        // Drag ghost (preview) that follows finger - THIS is the Qt Quick drag source
        Rectangle {
            id: dragGhost
            width: 120
            height: 32
            radius: 4
            color: "#9147ff"
            x: dragOverlay.ghostX - width / 2
            y: dragOverlay.ghostY - height / 2

            // Qt Quick Drag attached properties - DropAreas detect this item
            Drag.active: root.isTabDragging
            Drag.keys: ["streamchat/tab"]
            Drag.mimeData: ({
                "tabId": root.draggingTabId.toString(),
                "displayName": root.draggingTabText,
                "platform": root.draggingTabData ? root.draggingTabData.platform || "twitch" : "twitch",
                "channelId": root.draggingTabData ? root.draggingTabData.channelId || "" : "",
                "channelName": root.draggingTabData ? (root.draggingTabData.channelName || root.draggingTabData.channelId || "") : "",
                "isLive": root.draggingTabData && root.draggingTabData.isLive ? "true" : "false",
                "accountId": root.draggingTabData ? (root.draggingTabData.accountId || 0).toString() : "0"
            })
            Drag.hotSpot.x: width / 2
            Drag.hotSpot.y: height / 2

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
    }

    // Channel list drawer (left side)
    Drawer {
        id: channelDrawer
        Overlay.modal: DimBackground {}
        width: Math.min(root.width * 0.85, 320)
        height: root.height
        edge: Qt.LeftEdge

        background: Rectangle {
            color: "#18181b"
        }

        ChannelList {
            anchors.fill: parent
            model: channelModel

            onChannelSelected: function(platform, channelId) {
                Bridge.openChannel(platform, channelId)
                channelDrawer.close()
            }
            onCloseRequested: channelDrawer.close()
        }
    }

    // Settings drawer (right side)
    Drawer {
        id: settingsDrawer
        Overlay.modal: DimBackground {}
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
        Overlay.modal: DimBackground {}
        width: root.width
        height: Math.min(root.height, root.height * 0.5 + root.keyboardHeight)
        edge: Qt.BottomEdge
        onAboutToShow: {
            emotePicker.channelId = Bridge.emoteChannel(inputBar.connectionKey)
            emotePicker.loadEmotes()
        }
        onClosed: if (inputBar.writing) inputBar.write()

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
            id: emotePicker
            anchors.fill: parent
            anchors.bottomMargin: root.keyboardHeight

            onEmoteSelected: function(emoteName) {
                inputBar.insertEmote(emoteName)
                emotePickerDrawer.close()
            }
        }
    }

    // Video player drawer (bottom, covers most of screen)
    Drawer {
        id: videoDrawer
        Overlay.modal: DimBackground {}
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
        } else if (splitContainer.isLandscape && inputBar.writing) {
            inputBar.stopWriting()
            close.accepted = false
        } else if (fullscreenMode) {
            Bridge.fullscreenMode = false
            close.accepted = false
        }
    }

    Component.onCompleted: {
        console.log("StreamChat Mobile app started")
        // Load saved split layouts FIRST
        splitContainer.loadFromStorage()
        // Mark as ready so onCurrentTabChanged can work
        splitContainerReady = true
        // Then initialize split container with current tab if any
        if (currentTab) {
            splitContainer.switchToTab(currentTab.id, currentTab)
        }
    }
}
