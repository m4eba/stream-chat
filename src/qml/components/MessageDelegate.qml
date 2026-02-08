import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    height: contentColumn.height + 8
    width: parent ? parent.width : 300

    // Role data from model
    property string messageId: model.messageId || ""
    property string username: model.username || ""
    property string displayName: model.displayName || ""
    property string messageText: model.messageText || ""
    property date timestamp: model.timestamp || new Date()
    property string usernameColor: model.usernameColor || "#9147ff"
    property bool isAction: model.isAction || false
    property bool isFirstMessage: model.isFirstMessage || false
    property bool isDeleted: model.isDeleted || false
    property var badges: model.badges || []
    property var elements: model.elements || []

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        color: isFirstMessage ? "#1a3f1a" : "transparent"
        radius: 4
        opacity: isDeleted ? 0.5 : 1.0

        ColumnLayout {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 4
            spacing: 2

            // Username row with badges
            Flow {
                Layout.fillWidth: true
                spacing: 4

                // Badges
                Repeater {
                    model: badges

                    Image {
                        width: 18
                        height: 18
                        source: modelData.url
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                    }
                }

                // Username
                Text {
                    text: displayName || username
                    color: usernameColor
                    font.bold: true
                    font.pixelSize: 14
                }

                // Colon separator (not for actions)
                Text {
                    visible: !isAction
                    text: ":"
                    color: "#efeff1"
                    font.pixelSize: 14
                }
            }

            // Message content with inline emotes
            Flow {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: elements.length > 0 ? elements : [{ type: "text", text: messageText }]

                    Loader {
                        sourceComponent: modelData.type === "emote" ? emoteComponent : textComponent

                        Component {
                            id: textComponent
                            Text {
                                text: modelData.text || ""
                                color: isAction ? usernameColor : "#efeff1"
                                font.pixelSize: 14
                                font.italic: isAction
                                wrapMode: Text.Wrap
                            }
                        }

                        Component {
                            id: emoteComponent
                            Image {
                                width: 28
                                height: 28
                                source: modelData.url || ""
                                asynchronous: true
                                fillMode: Image.PreserveAspectFit

                                // Tooltip with emote name
                                ToolTip.visible: emoteMouseArea.containsMouse
                                ToolTip.text: modelData.code || ""

                                MouseArea {
                                    id: emoteMouseArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                }
                            }
                        }
                    }
                }
            }

            // Deleted indicator
            Text {
                visible: isDeleted
                text: "<message deleted>"
                color: "#71717a"
                font.pixelSize: 12
                font.italic: true
            }
        }
    }

    // Long press for context menu
    MouseArea {
        anchors.fill: parent
        onPressAndHold: contextMenu.popup()
    }

    Menu {
        id: contextMenu

        MenuItem {
            text: "Copy Message"
            onTriggered: {
                // TODO: Copy to clipboard
            }
        }

        MenuItem {
            text: "Copy Username"
            onTriggered: {
                // TODO: Copy username to clipboard
            }
        }

        MenuSeparator {}

        MenuItem {
            text: "Reply"
            onTriggered: {
                // TODO: Start reply
            }
        }
    }
}
