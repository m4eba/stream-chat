import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    width: parent ? parent.width : 300
    height: messageFlow.height + 8

    // Role data - passed from parent or model
    property string messageId: ""
    property string userId: ""
    property string username: ""
    property string displayName: ""
    property string messageText: ""
    property var timestamp: new Date()
    property string usernameColor: "#9147ff"
    property bool isAction: false
    property bool isFirstMessage: false
    property bool isDeleted: false
    property var badges: []
    property var elements: []

    // Background for first message / highlighted
    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        color: isFirstMessage ? "#1a3f1a" : "transparent"
        radius: 4
        opacity: isDeleted ? 0.5 : 1.0
    }

    // Single Flow for everything - badges, username, message all inline
    Flow {
        id: messageFlow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 4

        // Badges
        Repeater {
            model: badges

            Image {
                width: 18
                height: 18
                source: modelData.url || ""
                asynchronous: true
                fillMode: Image.PreserveAspectFit
                visible: status === Image.Ready
            }
        }

        // Username with colon (not for actions)
        Text {
            text: isAction ? (displayName || username) : (displayName || username) + ":"
            color: usernameColor
            font.bold: true
            font.pixelSize: 14
        }

        // Message content - render elements inline
        Repeater {
            model: elements.length > 0 ? elements : [{ type: "text", text: messageText }]

            Loader {
                // Determine component based on element type
                sourceComponent: {
                    if (modelData.type === "emote") return emoteComponent
                    if (modelData.type === "mention") return mentionComponent
                    if (modelData.type === "link") return linkComponent
                    return textComponent
                }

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
                        // Try multiple URL formats - prefer PNG over WebP
                        source: {
                            var url = modelData.url || ""
                            // Convert WebP URLs to PNG if possible (7TV, BTTV support this)
                            if (url.endsWith(".webp")) {
                                return url.replace(".webp", ".png")
                            }
                            return url
                        }
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit

                        // Fallback: try original URL if PNG fails
                        onStatusChanged: {
                            if (status === Image.Error && modelData.url) {
                                source = modelData.url
                            }
                        }
                    }
                }

                Component {
                    id: mentionComponent
                    Text {
                        text: modelData.text || ""
                        color: "#bf94ff"
                        font.pixelSize: 14
                        font.bold: true
                    }
                }

                Component {
                    id: linkComponent
                    Text {
                        text: modelData.text || ""
                        color: "#00b5e2"
                        font.pixelSize: 14
                        font.underline: true

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Qt.openUrlExternally(modelData.url || modelData.text)
                        }
                    }
                }
            }
        }
    }

    // Deleted indicator overlay
    Rectangle {
        visible: isDeleted
        anchors.fill: messageFlow
        anchors.margins: -4
        color: "#80000000"
        radius: 4

        Text {
            anchors.centerIn: parent
            text: "<message deleted>"
            color: "#71717a"
            font.pixelSize: 12
            font.italic: true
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
