import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import StreamChat

ApplicationWindow {
    id: root
    visible: true
    width: 400
    height: 800
    title: "StreamChat"

    // Material theme
    Material.theme: Material.Dark
    Material.accent: Material.Purple
    Material.primary: Material.BlueGrey

    // App state
    property bool fullscreenMode: bridge.fullscreenMode
    property int currentTabId: bridge.currentTabId

    // Handle fullscreen mode changes
    onFullscreenModeChanged: bridge.fullscreenMode = fullscreenMode

    // Main content
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top bar (hidden in fullscreen)
        TopBar {
            id: topBar
            Layout.fillWidth: true
            visible: !fullscreenMode
            height: visible ? 48 : 0

            onMenuClicked: sidebar.open()
            onSettingsClicked: settingsDrawer.open()
        }

        // Tab strip (hidden in fullscreen)
        TabStrip {
            id: tabStrip
            Layout.fillWidth: true
            visible: !fullscreenMode
            height: visible ? 44 : 0

            onSwipeDown: tabGrid.open()
            onSwipeUp: root.fullscreenMode = true
        }

        // Main content area
        StackLayout {
            id: contentStack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: bridge.tabCount > 0 ? 0 : 1

            // Chat content (when tabs exist)
            SplitContainer {
                id: splitContainer

                onSwipeLeft: if (fullscreenMode) bridge.nextTab()
                onSwipeRight: if (fullscreenMode) bridge.prevTab()
                onSwipeDownFromTop: root.fullscreenMode = false
            }

            // Empty state (no tabs)
            Item {
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 20

                    Label {
                        text: "No channels open"
                        font.pixelSize: 18
                        color: "#888"
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Button {
                        text: "Open Channels"
                        Layout.alignment: Qt.AlignHCenter
                        onClicked: sidebar.open()
                    }
                }
            }
        }

        // Chat input bar (hidden in fullscreen, only when tab exists)
        ChatInputBar {
            id: chatInput
            Layout.fillWidth: true
            visible: !fullscreenMode && bridge.tabCount > 0
            height: visible ? 56 : 0

            onSendMessage: (text) => {
                bridge.sendMessage(currentTabId, text)
            }
            onEmotePickerRequested: emotePicker.open()
        }
    }

    // Channel sidebar (fullscreen drawer)
    Drawer {
        id: sidebar
        width: parent.width
        height: parent.height
        edge: Qt.LeftEdge

        background: Rectangle {
            color: "#1a1a1a"
        }

        ChannelList {
            anchors.fill: parent

            onChannelSelected: (platform, channelId, channelName) => {
                bridge.openChannel(platform, channelId, channelName, 0)
                sidebar.close()
            }
            onCloseRequested: sidebar.close()
        }
    }

    // Settings drawer
    Drawer {
        id: settingsDrawer
        width: parent.width
        height: parent.height
        edge: Qt.RightEdge

        background: Rectangle {
            color: "#1a1a1a"
        }

        SettingsPage {
            anchors.fill: parent
            onCloseRequested: settingsDrawer.close()
        }
    }

    // Tab grid popup (swipe down on tabs)
    Popup {
        id: tabGrid
        width: parent.width
        height: parent.height * 0.6
        y: parent.height - height
        modal: true

        background: Rectangle {
            color: "#1a1a1a"
            radius: 16
        }

        TabGrid {
            anchors.fill: parent

            onTabSelected: (tabId) => {
                bridge.switchToTab(tabId)
                tabGrid.close()
            }
            onSwipeUp: tabGrid.close()
        }
    }

    // Emote picker (bottom sheet)
    Drawer {
        id: emotePicker
        width: parent.width
        height: parent.height * 0.4
        edge: Qt.BottomEdge

        background: Rectangle {
            color: "#1a1a1a"
            radius: 16
        }

        EmotePicker {
            anchors.fill: parent

            onEmoteSelected: (emoteName) => {
                chatInput.insertEmote(emoteName)
                emotePicker.close()
            }
        }
    }

    // Handle back button
    Shortcut {
        sequence: "Back"
        onActivated: {
            if (fullscreenMode) {
                fullscreenMode = false
            } else if (sidebar.visible) {
                sidebar.close()
            } else if (settingsDrawer.visible) {
                settingsDrawer.close()
            } else if (tabGrid.visible) {
                tabGrid.close()
            } else {
                // Minimize app
                Qt.quit()
            }
        }
    }

    // Handle swipe gestures for fullscreen navigation
    SwipeArea {
        anchors.fill: parent
        enabled: fullscreenMode
        z: fullscreenMode ? 1 : -1

        onSwipeLeft: bridge.nextTab()
        onSwipeRight: bridge.prevTab()
        onSwipeDown: root.fullscreenMode = false
    }

    Component.onCompleted: {
        console.log("StreamChat Mobile started")
    }
}

// Custom swipe area for gesture handling
Item {
    id: swipeAreaComponent

    component SwipeArea: Item {
        id: swipeArea

        signal swipeLeft()
        signal swipeRight()
        signal swipeUp()
        signal swipeDown()

        property real startX: 0
        property real startY: 0
        property real threshold: 50

        MouseArea {
            anchors.fill: parent
            propagateComposedEvents: true

            onPressed: (mouse) => {
                startX = mouse.x
                startY = mouse.y
            }

            onReleased: (mouse) => {
                let dx = mouse.x - startX
                let dy = mouse.y - startY

                if (Math.abs(dx) > Math.abs(dy)) {
                    if (dx > threshold) swipeArea.swipeRight()
                    else if (dx < -threshold) swipeArea.swipeLeft()
                } else {
                    if (dy > threshold) swipeArea.swipeDown()
                    else if (dy < -threshold) swipeArea.swipeUp()
                }
            }
        }
    }
}
