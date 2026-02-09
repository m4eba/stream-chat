import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat
import "../components"

Item {
    id: root

    property int tabId: -1
    property var channel: null

    // Connection key derived from channel info
    property string connectionKey: {
        if (!channel) return ""
        var platform = channel.platform || "twitch"
        var platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
        return platformNum + ":" + (channel.channelId || "") + ":" + (channel.accountId || 0)
    }

    // Reset state when channel changes
    onConnectionKeyChanged: {
        root.followingMessages = true
        // Force scroll to bottom after model updates
        Qt.callLater(function() {
            messageList.positionViewAtEnd()
        })
    }

    // Message model
    ChatMessageModel {
        id: messageModel
        connectionKey: root.connectionKey

        onNewMessageReceived: {
            // Auto-scroll to bottom when following
            if (root.followingMessages) {
                scrollToBottomTimer.restart()
            }
        }
    }

    // Track if we should auto-scroll to new messages
    property bool followingMessages: true

    Timer {
        id: scrollToBottomTimer
        interval: 50
        onTriggered: {
            if (root.followingMessages) {
                messageList.positionViewAtEnd()
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0e0e10"
    }

    // Connection status banner
    Rectangle {
        id: statusBanner
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: visible ? 28 : 0
        visible: messageModel.connectionState !== "connected" && root.connectionKey !== ""
        color: messageModel.connectionState === "connecting" ? "#f59e0b" :
               messageModel.connectionState === "reconnecting" ? "#f59e0b" :
               messageModel.connectionState === "error" ? "#dc2626" : "#3f3f46"

        Label {
            anchors.centerIn: parent
            text: {
                switch (messageModel.connectionState) {
                    case "connecting": return "Connecting..."
                    case "reconnecting": return "Reconnecting..."
                    case "error": return "Connection error"
                    case "disconnected": return "Disconnected"
                    default: return ""
                }
            }
            color: "white"
            font.pixelSize: 12
        }
    }

    // Message list
    ListView {
        id: messageList
        anchors.top: statusBanner.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        spacing: 2

        model: messageModel

        // Track user scrolling to toggle following mode
        onDraggingChanged: {
            if (dragging) {
                // User started dragging - stop auto-scroll immediately
                root.followingMessages = false
            }
        }

        onFlickStarted: {
            // Also stop following on flick
            root.followingMessages = false
        }

        onMovementEnded: {
            // Resume following when user scrolls to bottom
            if (atYEnd) {
                root.followingMessages = true
            }
        }

        onCountChanged: {
            // Auto-scroll when new messages arrive
            if (root.followingMessages) {
                scrollToBottomTimer.restart()
            }
        }

        delegate: MessagePaintedItem {
            width: messageList.width
            height: calculatedHeight > 0 ? calculatedHeight : 30
            connectionKey: root.connectionKey
            messageIndex: index
            emoteSize: 28
            fontSize: 14
            showBadges: true
        }

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        // Empty state
        Label {
            visible: messageList.count === 0 && root.connectionKey !== ""
            anchors.centerIn: parent
            text: messageModel.connectionState === "connected" ? "No messages yet" : "Waiting for connection..."
            color: "#71717a"
            font.pixelSize: 14
        }

        // Scroll to bottom button
        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 12
            width: 40
            height: 40
            radius: 20
            color: "#3f3f46"
            visible: !messageList.atYEnd && messageList.count > 0

            Label {
                anchors.centerIn: parent
                text: "\u2193"
                color: "#efeff1"
                font.pixelSize: 20
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.followingMessages = true
                    messageList.positionViewAtEnd()
                }
            }
        }
    }

    // No channel selected state
    ColumnLayout {
        anchors.centerIn: parent
        spacing: 8
        visible: root.connectionKey === ""

        Label {
            text: "Select a channel"
            font.pixelSize: 16
            color: "#71717a"
            Layout.alignment: Qt.AlignHCenter
        }
    }
}
