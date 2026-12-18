import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Effects
import QtQuick.Layouts

Rectangle {
    id: root
    implicitHeight: 64
    color: mouseArea.pressed ? "#3f3f46" : "transparent"

    property string displayName: ""
    property string platformName: ""
    property bool isLive: false
    property int viewerCount: 0
    property string gameName: ""
    property string profileImageUrl: ""
    property bool isFavorite: false

    signal clicked()
    signal favoriteClicked()
    signal removeClicked()

    // Below the buttons, so they stay tappable
    MouseArea {
        id: mouseArea
        anchors.fill: parent
        onClicked: root.clicked()
        onPressAndHold: channelMenu.popup()
    }

    Menu {
        id: channelMenu

        MenuItem {
            text: "Remove channel"
            onTriggered: root.removeClicked()
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        // Profile image
        Rectangle {
            width: 44
            height: 44
            radius: 22
            color: "#3f3f46"

            Image {
                anchors.fill: parent
                anchors.margins: 2
                source: profileImageUrl
                fillMode: Image.PreserveAspectCrop
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: circle
                }
                visible: profileImageUrl !== ""
            }

            Rectangle {
                id: circle
                anchors.fill: parent
                anchors.margins: 2
                radius: width / 2
                layer.enabled: true
                visible: false
            }

            // Live indicator ring
            Rectangle {
                visible: isLive
                anchors.fill: parent
                radius: parent.radius
                color: "transparent"
                border.width: 2
                border.color: "#eb0400"
            }
        }

        // Channel info
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                spacing: 6

                // Channel name
                Label {
                    text: displayName
                    font.pixelSize: 15
                    font.bold: true
                    color: "#efeff1"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Live badge
                Rectangle {
                    visible: isLive
                    width: liveText.width + 8
                    height: 16
                    radius: 3
                    color: "#eb0400"

                    Label {
                        id: liveText
                        anchors.centerIn: parent
                        text: "LIVE"
                        font.pixelSize: 10
                        font.bold: true
                        color: "white"
                    }
                }
            }

            // Platform and viewer count
            RowLayout {
                spacing: 8

                Label {
                    text: platformName
                    font.pixelSize: 12
                    color: "#71717a"
                }

                Label {
                    visible: isLive && viewerCount > 0
                    text: formatViewerCount(viewerCount) + " viewers"
                    font.pixelSize: 12
                    color: "#71717a"
                }
            }

            // Game name
            Label {
                visible: isLive && gameName !== ""
                text: gameName
                font.pixelSize: 11
                color: "#a1a1aa"
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        // Favorite button
        ToolButton {
            width: 36
            height: 36

            contentItem: Label {
                text: isFavorite ? "\u2605" : "\u2606"
                font.pixelSize: 20
                color: isFavorite ? "#fbbf24" : "#71717a"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                color: parent.hovered ? "#3f3f46" : "transparent"
                radius: 4
            }

            onClicked: root.favoriteClicked()
        }
    }

    // Bottom border
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 72
        height: 1
        color: "#27272a"
    }

    function formatViewerCount(count) {
        if (count >= 1000000) {
            return (count / 1000000).toFixed(1) + "M"
        } else if (count >= 1000) {
            return (count / 1000).toFixed(1) + "K"
        }
        return count.toString()
    }
}
