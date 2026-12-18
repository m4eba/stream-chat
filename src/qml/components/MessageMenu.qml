import QtQuick
import QtQuick.Controls

// Actions for a long-pressed chat message, shown at the bottom of the screen
Popup {
    id: root

    property bool canReply: true
    property string messageId: ""
    property string author: ""
    property string username: ""
    property string messageText: ""

    signal replyRequested(string messageId, string author)
    signal copyRequested(string text)

    function show(id, name, login, text) {
        messageId = id
        author = name || login
        username = login
        // "/me" messages are wrapped in a control sequence
        messageText = text.replace(/^\x01ACTION (.*)\x01$/, "$1")

        let entries = []
        // Messages sent from here have no id the chat server knows
        if (canReply && id !== "" && !id.startsWith("sent_")) {
            entries.push({ label: "Reply", run: () => root.replyRequested(root.messageId, root.author) })
        }
        entries.push({ label: "Copy message", run: () => root.copyRequested(root.messageText) })
        entries.push({ label: "Copy username", run: () => root.copyRequested(root.username) })
        for (const link of messageText.match(/https?:\/\/\S+/g) || []) {
            entries.push({ label: "Open " + link, run: () => Qt.openUrlExternally(link) })
        }
        actions.model = entries
        open()
    }

    parent: Overlay.overlay
    y: parent ? parent.height - height : 0
    width: parent ? parent.width : 0
    modal: true
    focus: true  // Lets the back button close it
    Overlay.modal: DimBackground {}
    padding: 8
    bottomPadding: 8 + SafeArea.margins.bottom

    background: Rectangle {
        color: "#18181b"
        border.color: "#2f2f33"
    }

    contentItem: Column {
        Label {
            width: parent.width
            padding: 12
            text: root.author + ": " + root.messageText
            textFormat: Text.PlainText
            color: "#adadb8"
            font.pixelSize: 13
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        Repeater {
            id: actions

            delegate: ItemDelegate {
                required property var modelData

                width: parent.width
                height: 48
                objectName: modelData.label
                contentItem: Text {
                    text: modelData.label
                    textFormat: Text.PlainText
                    color: "#efeff1"
                    font.pixelSize: 15
                    elide: Text.ElideMiddle
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    root.close()
                    modelData.run()
                }
            }
        }
    }
}
