import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    signal emoteSelected(string emoteName)

    property string channelId: ""
    property int currentCategory: 0
    property var emotes: []

    // Load emotes when category or channel changes
    onCurrentCategoryChanged: loadEmotes()
    onChannelIdChanged: loadEmotes()

    function loadEmotes() {
        var category = ""
        switch (currentCategory) {
            case 0: category = "recent"; break
            case 1: category = "channel"; break
            case 2: category = "global"; break
        }

        if (category === "recent") {
            emotes = Bridge.getRecentEmotes(50)
        } else if (category === "channel" && channelId !== "") {
            emotes = Bridge.getEmotes(channelId, "channel")
        } else {
            emotes = Bridge.getEmotes(channelId, "global")
        }
    }

    Component.onCompleted: loadEmotes()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Category tabs
        TabBar {
            id: categoryBar
            Layout.fillWidth: true
            currentIndex: root.currentCategory
            background: Rectangle { color: "#27272a" }

            onCurrentIndexChanged: root.currentCategory = currentIndex

            TabButton {
                text: "Recent"
                width: implicitWidth
                background: Rectangle {
                    color: parent.checked ? "#3f3f46" : "transparent"
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.checked ? "#efeff1" : "#a1a1aa"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            TabButton {
                text: "Channel"
                width: implicitWidth
                background: Rectangle {
                    color: parent.checked ? "#3f3f46" : "transparent"
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.checked ? "#efeff1" : "#a1a1aa"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            TabButton {
                text: "Global"
                width: implicitWidth
                background: Rectangle {
                    color: parent.checked ? "#3f3f46" : "transparent"
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.checked ? "#efeff1" : "#a1a1aa"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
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

                    onTextChanged: {
                        if (text.length > 0) {
                            root.emotes = Bridge.searchEmotes(text, root.channelId, 50)
                        } else {
                            loadEmotes()
                        }
                    }
                }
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

            model: root.emotes

            delegate: Item {
                width: emoteGrid.cellWidth
                height: emoteGrid.cellHeight

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    color: mouseArea.containsMouse ? "#3f3f46" : "transparent"
                    radius: 4

                    Image {
                        anchors.centerIn: parent
                        width: 32
                        height: 32
                        source: modelData.url || ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true

                        // Fallback text if image fails
                        Label {
                            visible: parent.status === Image.Error
                            anchors.centerIn: parent
                            text: modelData.code ? modelData.code.substring(0, 2) : "?"
                            color: "#71717a"
                            font.pixelSize: 12
                        }
                    }

                    MouseArea {
                        id: mouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            root.emoteSelected(modelData.code)
                            Bridge.recordEmoteUsage(modelData.code)
                        }
                    }
                }
            }

            // Empty state
            Label {
                visible: root.emotes.length === 0
                anchors.centerIn: parent
                text: root.currentCategory === 0 ? "No recent emotes" :
                      searchField.text.length > 0 ? "No emotes found" :
                      "Loading emotes..."
                color: "#71717a"
                font.pixelSize: 14
            }
        }
    }
}
