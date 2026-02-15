import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Item {
    id: root

    signal swipeLeft()
    signal swipeRight()
    signal swipeDownFromTop()
    signal playVideo(string platform, string channelLogin, string displayName)

    // Split pane data model
    // Each pane: { connectionKey, displayName, isLive, platform, channelId, accountId }
    property var panes: []
    property int paneIdCounter: 0

    // Auto-detect orientation for split direction
    property bool isLandscape: width > height

    // Add a pane from tab data
    function addPane(tabData) {
        if (!tabData) return

        var platform = tabData.platform || "twitch"
        var platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
        var connectionKey = platformNum + ":" + (tabData.channelId || "") + ":" + (tabData.accountId || 0)

        // Check if pane with this connection already exists
        for (var i = 0; i < panes.length; i++) {
            if (panes[i].connectionKey === connectionKey) {
                console.log("Pane already exists for: " + connectionKey)
                return
            }
        }

        var newPane = {
            id: paneIdCounter++,
            connectionKey: connectionKey,
            displayName: tabData.displayName || "Chat",
            isLive: tabData.isLive || false,
            platform: platform,
            channelId: tabData.channelId,
            channelName: tabData.channelName || tabData.channelId,
            accountId: tabData.accountId
        }

        var newPanes = panes.slice()
        newPanes.push(newPane)
        panes = newPanes

        console.log("Added pane: " + newPane.displayName + " (" + connectionKey + "), total: " + panes.length)
    }

    // Remove a pane by id
    function removePane(paneId) {
        var newPanes = []
        for (var i = 0; i < panes.length; i++) {
            if (panes[i].id !== paneId) {
                newPanes.push(panes[i])
            }
        }
        panes = newPanes
        console.log("Removed pane: " + paneId + ", remaining: " + panes.length)
    }

    // Clear all panes
    function clearPanes() {
        panes = []
    }

    // Set panes from current tab
    function setFromTab(tabData) {
        if (!tabData) {
            panes = []
            return
        }

        var platform = tabData.platform || "twitch"
        var platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
        var connectionKey = platformNum + ":" + (tabData.channelId || "") + ":" + (tabData.accountId || 0)

        panes = [{
            id: paneIdCounter++,
            connectionKey: connectionKey,
            displayName: tabData.displayName || "Chat",
            isLive: tabData.isLive || false,
            platform: platform,
            channelId: tabData.channelId,
            channelName: tabData.channelName || tabData.channelId,
            accountId: tabData.accountId
        }]
    }

    // Container for panes - uses Row or Column based on orientation
    Item {
        id: paneContainer
        anchors.fill: parent

        // Vertical split (portrait) - panes stacked top to bottom
        Column {
            id: verticalLayout
            anchors.fill: parent
            visible: !root.isLandscape && root.panes.length > 0

            Repeater {
                model: root.panes

                ChatPane {
                    width: parent.width
                    height: parent.height / root.panes.length
                    paneId: modelData.id
                    connectionKey: modelData.connectionKey
                    displayName: modelData.displayName
                    isLive: modelData.isLive
                    canClose: root.panes.length > 1
                    platform: modelData.platform
                    channelId: modelData.channelId
                    channelName: modelData.channelName

                    onCloseRequested: root.removePane(modelData.id)
                    onVideoRequested: function(platform, channelName) {
                        root.playVideo(platform, channelName, modelData.displayName)
                    }
                }
            }
        }

        // Horizontal split (landscape) - panes side by side
        Row {
            id: horizontalLayout
            anchors.fill: parent
            visible: root.isLandscape && root.panes.length > 0

            Repeater {
                model: root.panes

                ChatPane {
                    width: parent.width / root.panes.length
                    height: parent.height
                    paneId: modelData.id
                    connectionKey: modelData.connectionKey
                    displayName: modelData.displayName
                    isLive: modelData.isLive
                    canClose: root.panes.length > 1
                    platform: modelData.platform
                    channelId: modelData.channelId
                    channelName: modelData.channelName

                    onCloseRequested: root.removePane(modelData.id)
                    onVideoRequested: function(platform, channelName) {
                        root.playVideo(platform, channelName, modelData.displayName)
                    }
                }
            }
        }

        // Divider between panes (visual only for now)
        Repeater {
            model: root.panes.length > 1 ? root.panes.length - 1 : 0

            Rectangle {
                color: "#3f3f46"
                visible: root.panes.length > 1

                x: root.isLandscape ? (index + 1) * (parent.width / root.panes.length) - 1 : 0
                y: root.isLandscape ? 0 : (index + 1) * (parent.height / root.panes.length) - 1
                width: root.isLandscape ? 2 : parent.width
                height: root.isLandscape ? parent.height : 2
            }
        }
    }

    // Empty state
    ColumnLayout {
        anchors.centerIn: parent
        spacing: 8
        visible: root.panes.length === 0

        Label {
            text: "Select a channel"
            color: "#71717a"
            font.pixelSize: 16
            Layout.alignment: Qt.AlignHCenter
        }
    }

    // Swipe gesture detection for fullscreen mode
    property real startX: 0
    property real startY: 0

    MouseArea {
        anchors.fill: parent
        propagateComposedEvents: true
        enabled: Bridge.fullscreenMode

        onPressed: function(mouse) {
            startX = mouse.x
            startY = mouse.y
            mouse.accepted = false
        }

        onReleased: function(mouse) {
            var dx = mouse.x - startX
            var dy = mouse.y - startY

            // Horizontal swipe - change tabs
            if (Math.abs(dx) > Math.abs(dy) && Math.abs(dx) > 80) {
                if (dx > 0) {
                    root.swipeRight()
                } else {
                    root.swipeLeft()
                }
            }

            // Swipe down from top edge - exit fullscreen
            if (startY < 50 && dy > 60) {
                root.swipeDownFromTop()
            }

            mouse.accepted = false
        }
    }
}
