import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    signal emoteSelected(string emoteName)

    property int currentCategory: 0

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Category tabs
        TabBar {
            id: categoryBar
            Layout.fillWidth: true
            background: Rectangle { color: "#27272a" }

            TabButton {
                text: "Recent"
                width: implicitWidth
            }
            TabButton {
                text: "7TV"
                width: implicitWidth
            }
            TabButton {
                text: "BTTV"
                width: implicitWidth
            }
            TabButton {
                text: "FFZ"
                width: implicitWidth
            }
            TabButton {
                text: "Twitch"
                width: implicitWidth
            }
        }

        // Emote grid
        GridView {
            id: emoteGrid
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 8

            cellWidth: 48
            cellHeight: 48
            clip: true

            // TODO: Connect to EmoteCache for actual emotes
            model: 50  // Placeholder

            delegate: Item {
                width: emoteGrid.cellWidth
                height: emoteGrid.cellHeight

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    color: mouseArea.containsMouse ? "#3f3f46" : "transparent"
                    radius: 4

                    // Placeholder emote
                    Label {
                        anchors.centerIn: parent
                        text: ["\uD83D\uDE00", "\uD83D\uDE02", "\uD83D\uDE0D", "\uD83E\uDD14",
                               "\uD83D\uDE31", "\uD83D\uDE22", "\uD83D\uDE21", "\uD83E\uDD29"][index % 8]
                        font.pixelSize: 24
                    }

                    MouseArea {
                        id: mouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.emoteSelected("Kappa")  // Placeholder
                    }
                }
            }
        }

        // Search bar
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: 8
            height: 36
            color: "#27272a"
            radius: 8

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                Label {
                    text: "\uD83D\uDD0D"
                    font.pixelSize: 14
                    color: "#71717a"
                }

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: "Search emotes..."
                    placeholderTextColor: "#71717a"
                    color: "#efeff1"
                    font.pixelSize: 13
                    background: null
                }
            }
        }
    }
}
