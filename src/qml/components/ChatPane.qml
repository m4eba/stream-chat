import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Rectangle {
    id: root
    color: "#0e0e10"

    property int tabId: -1
    property var connectionKey: null

    // Create message model when tabId changes
    ChatMessageModel {
        id: messageModel
        // Note: This would need to be initialized with the connection key
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Pane header (only in split mode, not fullscreen)
        PaneHeader {
            id: paneHeader
            Layout.fillWidth: true
            visible: !bridge.fullscreenMode
            height: visible ? 32 : 0
            tabId: root.tabId

            onCloseClicked: {
                // TODO: Remove pane from split
                bridge.closeTab(tabId)
            }
            onVideoClicked: {
                // TODO: Add video pane
            }
        }

        // Message list
        ListView {
            id: messageList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            verticalLayoutDirection: ListView.TopToBottom
            spacing: 4

            model: messageModel

            delegate: MessageDelegate {
                width: messageList.width
            }

            // Auto-scroll to bottom on new messages
            onCountChanged: {
                if (atYEnd) {
                    positionViewAtEnd()
                }
            }

            // Scroll indicator
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            // Empty state
            Label {
                visible: messageList.count === 0
                anchors.centerIn: parent
                text: messageModel.connectionState === "connecting" ? "Connecting..." :
                      messageModel.connectionState === "connected" ? "Waiting for messages..." :
                      messageModel.connectionState === "error" ? "Connection error" :
                      "Not connected"
                color: "#71717a"
                font.pixelSize: 14
            }
        }

        // Connection status bar (when not connected)
        Rectangle {
            Layout.fillWidth: true
            height: messageModel.connectionState !== "connected" ? 24 : 0
            visible: height > 0
            color: messageModel.connectionState === "error" ? "#7f1d1d" :
                   messageModel.connectionState === "connecting" ? "#1e3a5f" :
                   "#27272a"

            Label {
                anchors.centerIn: parent
                text: messageModel.connectionState === "connecting" ? "Connecting..." :
                      messageModel.connectionState === "reconnecting" ? "Reconnecting..." :
                      messageModel.connectionState === "error" ? "Connection failed" :
                      "Disconnected"
                font.pixelSize: 11
                color: "#efeff1"
            }
        }
    }
}
