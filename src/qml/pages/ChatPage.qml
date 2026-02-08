import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import StreamChat
import "../components"

Page {
    id: root

    property int tabId: -1
    property var channel: null

    background: Rectangle {
        color: "#0e0e10"
    }

    header: ToolBar {
        height: 48
        Material.background: "#18181b"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            ToolButton {
                icon.source: "qrc:/icons/menu.svg"
                icon.color: "#efeff1"
                onClicked: channelDrawer.open()
            }

            Label {
                text: channel ? channel.displayName : "Chat"
                font.pixelSize: 16
                font.bold: true
                color: "#efeff1"
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            // Live indicator
            Rectangle {
                visible: channel && channel.isLive
                width: 8
                height: 8
                radius: 4
                color: "#eb0400"
            }

            ToolButton {
                icon.source: "qrc:/icons/settings.svg"
                icon.color: "#efeff1"
                onClicked: chatMenu.open()
            }
        }
    }

    // Message list
    ListView {
        id: messageList
        anchors.fill: parent
        clip: true
        verticalLayoutDirection: ListView.TopToBottom
        spacing: 4

        model: ChatMessageModel {
            // connectionKey would be set here
        }

        delegate: MessageDelegate {
            width: messageList.width
        }

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
    }

    // Chat menu popup
    Menu {
        id: chatMenu

        MenuItem {
            text: "Add Video"
            enabled: channel && channel.isLive
            onTriggered: {
                // Split and add video
            }
        }

        MenuItem {
            text: "Clear Chat"
            onTriggered: {
                // Clear messages
            }
        }

        MenuSeparator {}

        MenuItem {
            text: "Channel Settings"
            onTriggered: {
                // Open channel settings
            }
        }
    }
}
