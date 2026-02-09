import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    property var model: null

    signal channelSelected(string platform, string channelId, string displayName)
    signal closeRequested()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        Rectangle {
            Layout.fillWidth: true
            height: 56
            color: "#18181b"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 8
                spacing: 8

                Label {
                    text: "Channels"
                    font.pixelSize: 20
                    font.bold: true
                    color: "#efeff1"
                    Layout.fillWidth: true
                }

                ToolButton {
                    icon.source: "qrc:/icons/close.svg"
                    icon.color: "#efeff1"
                    icon.width: 24
                    icon.height: 24
                    onClicked: root.closeRequested()
                }
            }
        }

        // Search bar
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: 12
            height: 40
            color: "#27272a"
            radius: 8

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                Label {
                    text: "\uD83D\uDD0D"
                    font.pixelSize: 16
                    color: "#71717a"
                }

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: "Search channels..."
                    placeholderTextColor: "#71717a"
                    color: "#efeff1"
                    background: null
                }
            }
        }

        // Channel list
        ListView {
            id: channelListView
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            model: root.model

            delegate: ChannelListItem {
                width: channelListView.width
                displayName: model.displayName
                platformName: model.platform
                isLive: model.isLive
                viewerCount: model.viewerCount
                gameName: model.gameName
                profileImageUrl: model.profileImageUrl
                isFavorite: model.isFavorite

                onClicked: root.channelSelected(model.platform, model.channelId, model.displayName)
                onFavoriteClicked: root.model.setFavorite(index, !model.isFavorite)
            }

            // Pull to refresh
            property bool refreshing: false

            onContentYChanged: {
                if (contentY < -80 && !refreshing) {
                    refreshing = true
                    if (root.model) root.model.refresh()
                    refreshTimer.start()
                }
            }

            Timer {
                id: refreshTimer
                interval: 1000
                onTriggered: channelListView.refreshing = false
            }

            // Empty state
            Label {
                visible: channelListView.count === 0
                anchors.centerIn: parent
                text: "No channels added yet"
                color: "#71717a"
                font.pixelSize: 14
            }
        }

        // Add channel button
        Button {
            Layout.fillWidth: true
            Layout.margins: 12
            text: "Add Channel"
            background: Rectangle { color: "#9147ff" }

            onClicked: addChannelDialog.open()
        }
    }

    // Add channel dialog
    Dialog {
        id: addChannelDialog
        title: "Add Channel"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        width: parent.width - 48

        ColumnLayout {
            anchors.fill: parent
            spacing: 16

            ComboBox {
                id: platformCombo
                Layout.fillWidth: true
                model: ["Twitch", "Kick", "YouTube"]
            }

            TextField {
                id: channelNameField
                Layout.fillWidth: true
                placeholderText: "Channel name or URL"
            }
        }

        onAccepted: {
            if (channelNameField.text.trim() !== "") {
                let platform = platformCombo.currentText.toLowerCase()
                let channelName = channelNameField.text.trim()
                Bridge.addChannel(platform, channelName, channelName)
                channelNameField.text = ""
            }
        }
    }
}
