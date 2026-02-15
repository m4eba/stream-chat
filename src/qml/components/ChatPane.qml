import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    property int paneId: -1
    property string connectionKey: ""
    property string displayName: ""
    property bool isLive: false
    property bool canClose: true
    property string platform: "twitch"
    property string channelId: ""
    property string channelName: ""  // Login name for video API

    signal closeRequested()
    signal videoRequested(string platform, string channelName)

    // Track if we should auto-scroll to new messages
    property bool followingMessages: true

    // Reset state when connection changes
    onConnectionKeyChanged: {
        root.followingMessages = true
        Qt.callLater(function() {
            messageList.positionViewAtEnd()
        })
    }

    // Message model
    ChatMessageModel {
        id: messageModel
        connectionKey: root.connectionKey

        onNewMessageReceived: {
            if (root.followingMessages) {
                scrollToBottomTimer.restart()
            }
        }
    }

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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Pane header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            color: "#18181b"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 4
                spacing: 8

                // Live indicator
                Rectangle {
                    visible: root.isLive
                    width: 8
                    height: 8
                    radius: 4
                    color: "#eb0400"
                }

                // Channel name
                Label {
                    text: root.displayName || "Chat"
                    color: "#efeff1"
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Video button (only visible when channel is live)
                Rectangle {
                    visible: root.isLive
                    width: 28
                    height: 24
                    radius: 4
                    color: videoMouseArea.pressed ? "#4f4f53" : videoMouseArea.containsMouse ? "#3f3f46" : "transparent"

                    Label {
                        anchors.centerIn: parent
                        text: "\u25B6"
                        color: "#9147ff"
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: videoMouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.videoRequested(root.platform, root.channelName || root.channelId)
                    }
                }

                // Close button
                Rectangle {
                    visible: root.canClose
                    width: 28
                    height: 24
                    radius: 4
                    color: closeMouseArea.containsMouse ? "#3f3f46" : "transparent"

                    Label {
                        anchors.centerIn: parent
                        text: "\u00D7"
                        color: "#adadb8"
                        font.pixelSize: 16
                    }

                    MouseArea {
                        id: closeMouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.closeRequested()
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
        }

        // Connection status banner
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 24 : 0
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
                font.pixelSize: 11
            }
        }

        // Message list
        ListView {
            id: messageList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2

            model: messageModel

            onDraggingChanged: {
                if (dragging) {
                    root.followingMessages = false
                }
            }

            onFlickStarted: {
                root.followingMessages = false
            }

            onMovementEnded: {
                if (atYEnd) {
                    root.followingMessages = true
                }
            }

            onCountChanged: {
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
                font.pixelSize: 13
            }
        }
    }

    // Scroll to bottom button
    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        width: 36
        height: 36
        radius: 18
        color: "#3f3f46"
        visible: !messageList.atYEnd && messageList.count > 0

        Label {
            anchors.centerIn: parent
            text: "\u2193"
            color: "#efeff1"
            font.pixelSize: 18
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
