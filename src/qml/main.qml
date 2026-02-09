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

    function findTabIndex(tabId) {
        var tabs = Bridge.tabs
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === tabId) return i
        }
        return 0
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

        // Tab strip (hideable in fullscreen)
        TabStrip {
            id: tabStrip
            Layout.fillWidth: true
            visible: !fullscreenMode && Bridge.tabCount > 0
            Layout.preferredHeight: visible ? 40 : 0

            tabs: Bridge.tabs
            currentTabId: Bridge.currentTabId

            onTabSelected: function(tabId) {
                Bridge.switchToTab(tabId)
            }
            onTabClosed: function(tabId) {
                Bridge.closeTab(tabId)
            }
            onSwipeUp: Bridge.fullscreenMode = true
        }

        // Main content area
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Show chat page when we have a tab
            ChatPage {
                id: chatPage
                anchors.fill: parent
                visible: Bridge.tabCount > 0

                tabId: Bridge.currentTabId
                channel: currentTab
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
        }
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
        if (channelDrawer.opened) {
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
    }
}
