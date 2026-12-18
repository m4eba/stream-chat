import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    property string paneId: ""
    property string connectionKey: ""
    property string displayName: ""
    property bool isLive: false
    property bool canClose: true
    property string platform: "twitch"
    property string channelId: ""
    property string channelName: ""  // Login name for video API

    property int fontSize: 14
    property int emoteSize: 28
    property bool showBadges: true
    property bool showDeletedMessages: true
    property bool canReply: true

    // Reference to parent split container for drag coordination
    property var splitContainer: null

    signal closeRequested()
    signal videoRequested(string platform, string channelName)
    signal replyRequested(string messageId, string author)
    signal copyRequested(string text)
    signal paneDragStarted(string paneId, real globalX, real globalY)
    signal paneDragPositionChanged(real globalX, real globalY)
    signal paneDragEnded()

    // Drag support - activated by long press on header
    property bool isBeingDragged: false
    Drag.active: isBeingDragged
    Drag.keys: ["streamchat/pane"]
    Drag.mimeData: ({ "paneId": root.paneId })
    Drag.hotSpot.x: width / 2
    Drag.hotSpot.y: 16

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
        paused: !root.followingMessages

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
            id: headerRect
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            color: root.isBeingDragged ? "#2f2f33" : "#18181b"

            // Long-press timer for drag (1 second, like tabs)
            Timer {
                id: headerLongPressTimer
                interval: 1000
                onTriggered: {
                    if (headerMouseArea.pressed) {
                        root.isBeingDragged = true
                        console.log("Pane drag started: " + root.paneId + " splitContainer=" + root.splitContainer)
                        if (root.splitContainer) {
                            console.log("Calling startDrag on splitContainer")
                            root.splitContainer.startDrag(root.paneId)
                        } else {
                            console.log("ERROR: splitContainer is null!")
                        }
                        var globalPos = headerRect.mapToGlobal(headerMouseArea.mouseX, headerMouseArea.mouseY)
                        root.paneDragStarted(root.paneId, globalPos.x, globalPos.y)
                    }
                }
            }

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
                    id: videoBtn
                    visible: root.isLive
                    width: 28
                    height: 24
                    radius: 4
                    color: "transparent"

                    ToolButton {
                        anchors.fill: parent
                        padding: 0
                        icon.source: "qrc:/icons/play.svg"
                        icon.color: "#9147ff"
                        icon.width: 18
                        icon.height: 18
                    }
                }

                // Close button
                Rectangle {
                    id: closeBtn
                    visible: root.canClose
                    width: 28
                    height: 24
                    radius: 4
                    color: "transparent"

                    Label {
                        anchors.centerIn: parent
                        text: "\u00D7"
                        color: "#adadb8"
                        font.pixelSize: 16
                    }
                }
            }

            // Header mouse area ON TOP of everything for long-press drag
            MouseArea {
                id: headerMouseArea
                anchors.fill: parent
                z: 10  // On top of RowLayout

                onPressed: function(mouse) {
                    headerLongPressTimer.start()
                }

                onPositionChanged: function(mouse) {
                    if (root.isBeingDragged) {
                        var globalPos = headerRect.mapToGlobal(mouse.x, mouse.y)
                        root.paneDragPositionChanged(globalPos.x, globalPos.y)
                    }
                }

                onReleased: function(mouse) {
                    headerLongPressTimer.stop()
                    if (root.isBeingDragged) {
                        if (root.splitContainer) {
                            root.splitContainer.dropDrag()
                            root.splitContainer.endDrag()
                        }
                        root.paneDragEnded()
                        root.isBeingDragged = false
                    }
                }

                onCanceled: {
                    headerLongPressTimer.stop()
                    if (root.isBeingDragged) {
                        if (root.splitContainer) {
                            root.splitContainer.endDrag()
                        }
                        root.paneDragEnded()
                        root.isBeingDragged = false
                    }
                }

                onClicked: function(mouse) {
                    // Don't handle click if we were dragging
                    if (root.isBeingDragged) return

                    // Check if click is in close button area
                    if (closeBtn.visible) {
                        var btnPos = closeBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + closeBtn.width &&
                            mouse.y >= btnPos.y && mouse.y <= btnPos.y + closeBtn.height) {
                            root.closeRequested()
                            return
                        }
                    }

                    // Check if click is in video button area
                    if (videoBtn.visible) {
                        var vidPos = videoBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= vidPos.x && mouse.x <= vidPos.x + videoBtn.width &&
                            mouse.y >= vidPos.y && mouse.y <= vidPos.y + videoBtn.height) {
                            root.videoRequested(root.platform, root.channelName || root.channelId)
                            return
                        }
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
                if (atYBeginning) {
                    const added = messageModel.loadMoreHistory()
                    if (added > 0) {
                        // Stay at the message that was on top
                        positionViewAtIndex(added, ListView.Beginning)
                        return
                    }
                }
                if (atYEnd) {
                    root.followingMessages = true
                }
            }

            onCountChanged: {
                if (root.followingMessages) {
                    scrollToBottomTimer.restart()
                }
            }

            // Rotating the phone, the keyboard or dragging the split handle
            onWidthChanged: scrollToBottomTimer.restart()
            onHeightChanged: scrollToBottomTimer.restart()

            delegate: Column {
                width: messageList.width

                Label {
                    width: parent.width
                    visible: timeHeader !== ""
                    padding: 8
                    text: timeHeader
                    color: "#71717a"
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                }

                MessagePaintedItem {
                    width: parent.width
                    height: calculatedHeight > 0 ? calculatedHeight : 30
                    message: chatMessage
                    emoteSize: root.emoteSize
                    fontSize: root.fontSize
                    showBadges: root.showBadges
                    showDeleted: root.showDeletedMessages

                    MouseArea {
                        anchors.fill: parent
                        onPressAndHold: messageMenu.show(
                            messageId, displayName, username,
                            isDeleted && !root.showDeletedMessages ? "" : messageText)
                    }
                }
            }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                onPressedChanged: root.followingMessages = !pressed && messageList.atYEnd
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

    MessageMenu {
        id: messageMenu
        canReply: root.canReply
        onReplyRequested: (messageId, author) => root.replyRequested(messageId, author)
        onCopyRequested: (text) => root.copyRequested(text)
    }

    // Scroll to bottom button
    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        width: Math.max(36, resumeLabel.implicitWidth + 24)
        height: 36
        radius: 18
        color: "#3f3f46"
        visible: !root.followingMessages && messageList.count > 0

        Label {
            id: resumeLabel
            anchors.centerIn: parent
            text: "\u2193" + (messageModel.newWhilePaused > 0 ? " " + messageModel.newWhilePaused + " new" : "")
            color: "#efeff1"
            font.pixelSize: messageModel.newWhilePaused > 0 ? 13 : 18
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
