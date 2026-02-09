import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts

Rectangle {
    id: root
    height: 56
    color: "#18181b"

    property int tabId: -1

    signal sendMessage(string message)
    signal emotePickerRequested()

    function insertEmote(emoteName) {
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

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        spacing: 8

        // Emote button
        ToolButton {
            width: 40
            height: 40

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

            onClicked: root.emotePickerRequested()
        }

        // Text input
        TextField {
            id: messageInput
            Layout.fillWidth: true
            Layout.fillHeight: true
            placeholderText: "Send a message"
            placeholderTextColor: "#71717a"
            color: "#efeff1"
            font.pixelSize: 14

            background: Rectangle {
                color: "#27272a"
                radius: 8
            }

            // Submit on Enter
            Keys.onReturnPressed: {
                if (text.trim() !== "") {
                    root.sendMessage(text.trim())
                    text = ""
                }
            }
        }

        // Send button
        ToolButton {
            width: 40
            height: 40
            enabled: messageInput.text.trim() !== ""

            contentItem: Label {
                text: "\u27A4"
                font.pixelSize: 18
                color: parent.enabled ? "#9147ff" : "#71717a"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.enabled ? (parent.hovered ? "#7c3aed" : "#6d28d9") : "#27272a"
                radius: 8
            }

            onClicked: {
                if (messageInput.text.trim() !== "") {
                    root.sendMessage(messageInput.text.trim())
                    messageInput.text = ""
                }
            }
        }
    }
}
