import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    property var model: null

    signal channelSelected(string platform, string channelId)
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
                    // The Material label would move out of this low field when it has focus
                    placeholderText: activeFocus || displayText !== "" ? "" : "Search channels..."
                    inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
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
                readonly property bool matches: model.displayName.toLowerCase().includes(
                    searchField.displayText.trim().toLowerCase())

                width: channelListView.width
                height: matches ? implicitHeight : 0
                visible: matches
                displayName: model.displayName
                platformName: model.platform
                isLive: model.isLive
                viewerCount: model.viewerCount
                gameName: model.gameName
                profileImageUrl: model.profileImageUrl
                isFavorite: model.isFavorite

                onClicked: root.channelSelected(model.platform, model.channelId)
                onFavoriteClicked: root.model.setFavorite(index, !model.isFavorite)
                onRemoveClicked: root.model.removeChannel(index)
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
        Overlay.modal: DimBackground {}

        property bool joining: false
        property string error: ""

        // displayText has the word the keyboard is still composing, text does not
        readonly property string channelName: channelNameField.displayText.trim()

        function join() {
            channelNameField.text = channelName  // Read-only would drop the composed word
            error = ""
            joining = true
            Bridge.joinChannel(platformCombo.currentText.toLowerCase(), channelName)
        }

        // Wide and low in landscape, where the keyboard leaves little height
        property bool isLandscape: Screen.width > Screen.height

        title: isLandscape ? "" : "Add Channel"
        modal: true
        focus: true
        // Leaves room for the keyboard
        x: 24
        y: isLandscape ? 0 : 24
        width: isLandscape ? 560 : parent.width - 48
        topPadding: isLandscape ? 16 : undefined
        bottomPadding: isLandscape ? 0 : undefined

        onOpened: channelNameField.forceActiveFocus()
        onClosed: {
            Bridge.cancelJoin()
            joining = false
            error = ""
            channelNameField.clear()
        }

        Connections {
            target: Bridge
            function onChannelJoined() {
                addChannelDialog.close()
                root.closeRequested()
            }
            function onChannelJoinFailed(error) {
                addChannelDialog.joining = false
                addChannelDialog.error = error
            }
        }

        GridLayout {
            anchors.fill: parent
            columns: addChannelDialog.isLandscape ? 2 : 1
            rowSpacing: 16
            columnSpacing: 16

            ComboBox {
                id: platformCombo
                Layout.fillWidth: !addChannelDialog.isLandscape
                model: ["Twitch", "Kick"]
                enabled: !addChannelDialog.joining
            }

            TextField {
                id: channelNameField
                Layout.fillWidth: true
                placeholderText: "Channel name or URL"
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
                readOnly: addChannelDialog.joining
                EnterKey.type: Qt.EnterKeyGo
                onAccepted: if (addChannelDialog.channelName !== "" && !addChannelDialog.joining) addChannelDialog.join()
            }

            Label {
                Layout.fillWidth: true
                Layout.columnSpan: parent.columns
                visible: addChannelDialog.error !== ""
                text: addChannelDialog.error
                textFormat: Text.PlainText
                color: "#f87171"
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        footer: Row {
            layoutDirection: Qt.RightToLeft
            padding: 12
            spacing: 8

            Button {
                text: addChannelDialog.joining ? "Joining..." : "Join"
                flat: true
                enabled: !addChannelDialog.joining && addChannelDialog.channelName !== ""
                onClicked: addChannelDialog.join()
            }
            Button {
                text: "Cancel"
                flat: true
                onClicked: addChannelDialog.close()
            }
        }
    }
}
