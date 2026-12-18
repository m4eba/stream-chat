import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts

Rectangle {
    id: root
    implicitHeight: 56 + (replyBanner.visible ? replyBanner.height : 0)
    color: "#18181b"

    property int tabId: -1

    property bool canSend: true  // Only with an account

    // displayText has the word the keyboard is still composing, text does not
    readonly property string message: messageInput.displayText.trim()

    property string replyConnectionKey: ""
    property string replyMessageId: ""
    property string replyAuthor: ""

    signal sendMessage(string message)
    signal sendReply(string connectionKey, string messageId, string message)
    signal emotePickerRequested()

    // A reply belongs to the chat it was started in
    onTabIdChanged: cancelReply()

    function startReply(connectionKey, messageId, author) {
        replyConnectionKey = connectionKey
        replyMessageId = messageId
        replyAuthor = author
        messageInput.forceActiveFocus()
    }

    function cancelReply() {
        replyMessageId = ""
    }

    function submit() {
        const message = root.message
        if (message === "" || !canSend) return
        if (replyMessageId !== "") {
            sendReply(replyConnectionKey, replyMessageId, message)
            cancelReply()
        } else {
            sendMessage(message)
        }
        messageInput.clear()
    }

    function insertEmote(emoteName) {
        Qt.inputMethod.commit()
        let cursorPos = messageInput.cursorPosition
        let text = messageInput.text
        let newText = text.substring(0, cursorPos) + emoteName + " " + text.substring(cursorPos)
        messageInput.text = newText
        messageInput.cursorPosition = cursorPos + emoteName.length + 1
    }

    // Top border
    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: "#2f2f33"
    }

    Item {
        id: replyBanner
        anchors.top: parent.top
        width: parent.width
        height: 36
        visible: root.replyMessageId !== ""

        Label {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 48
            text: "Replying to " + root.replyAuthor
            textFormat: Text.PlainText
            color: "#adadb8"
            font.pixelSize: 13
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        ToolButton {
            anchors.right: parent.right
            width: 48
            height: parent.height
            contentItem: Text {
                text: "\u00D7"
                color: "#adadb8"
                font.pixelSize: 18
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: root.cancelReply()
        }
    }

    RowLayout {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 8
        height: 40
        spacing: 8

        // Emote button
        ToolButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40

            contentItem: Label {
                text: "\uD83D\uDE00"
                font.pixelSize: 20
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#3f3f46" : "#27272a"
                radius: 8
            }

            enabled: root.canSend
            opacity: enabled ? 1 : 0.4
            onClicked: root.emotePickerRequested()
        }

        // Text input
        TextField {
            id: messageInput
            Layout.fillWidth: true
            Layout.fillHeight: true
            enabled: root.canSend
            // The Material label would move out of this low field when it has focus
            placeholderText: activeFocus || displayText !== "" ? ""
                : root.canSend ? "Send a message" : "Log in to send messages"
            verticalAlignment: TextInput.AlignVCenter
            topPadding: 0
            bottomPadding: 0
            placeholderTextColor: "#71717a"
            color: "#efeff1"
            font.pixelSize: 14

            background: Rectangle {
                color: "#27272a"
                radius: 8
            }

            // Submit on Enter
            Keys.onReturnPressed: root.submit()
        }

        // Send button
        ToolButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            enabled: root.canSend && root.message !== ""

            icon.source: "qrc:/icons/send.svg"
            icon.color: enabled ? "white" : "#71717a"
            icon.width: 20
            icon.height: 20

            background: Rectangle {
                color: parent.enabled ? (parent.hovered ? "#7c3aed" : "#6d28d9") : "#27272a"
                radius: 8
            }

            onClicked: root.submit()
        }
    }
}
