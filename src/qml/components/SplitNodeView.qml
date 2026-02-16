import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

/**
 * Recursive split view component.
 * Renders either a single pane (leaf) or two nested SplitViews (branch).
 */
Item {
    id: root

    // Node data from split tree
    // Leaf: { type: "leaf", id, contentType, connectionKey, displayName, platform, channelId, channelName, isLive }
    // Branch: { type: "branch", id, direction, splitRatio, childA, childB }
    property var node: null

    // Reference to parent SplitContainer for coordination
    property var splitContainer: null

    // Signals for tree modifications
    signal splitRequested(string nodeId, string direction, var newPaneData, bool insertFirst)
    signal removeRequested(string nodeId)
    signal ratioUpdated(string nodeId, real newRatio)

    // Render based on node type
    Loader {
        id: contentLoader
        anchors.fill: parent
        sourceComponent: {
            if (!root.node) return emptyComponent
            if (root.node.type === "leaf") return leafComponent
            if (root.node.type === "branch") return branchComponent
            return emptyComponent
        }
    }

    // Empty state
    Component {
        id: emptyComponent
        Rectangle {
            color: "#0e0e10"
            Label {
                anchors.centerIn: parent
                text: "No content"
                color: "#71717a"
            }
        }
    }

    // Leaf node - single pane
    Component {
        id: leafComponent
        Item {
            id: leafItem

            // Render ChatPane or VideoPane based on contentType
            Loader {
                anchors.fill: parent
                sourceComponent: {
                    if (!root.node) return null
                    return root.node.contentType === "video" ? videoPaneComponent : chatPaneComponent
                }
            }

            Component {
                id: chatPaneComponent
                ChatPane {
                    paneId: root.node ? root.node.id : ""
                    connectionKey: root.node ? root.node.connectionKey : ""
                    displayName: root.node ? root.node.displayName : ""
                    isLive: root.node ? root.node.isLive : false
                    canClose: root.splitContainer ? root.splitContainer.canClosePanes : false
                    platform: root.node ? root.node.platform : "twitch"
                    channelId: root.node ? root.node.channelId : ""
                    channelName: root.node ? root.node.channelName : ""

                    // Pass splitContainer for drag coordination
                    property var splitContainer: root.splitContainer

                    onCloseRequested: root.removeRequested(root.node.id)
                    onVideoRequested: function(platform, channelName) {
                        // Split and add video pane
                        let direction = root.width > root.height ? "horizontal" : "vertical"
                        root.splitRequested(root.node.id, direction, {
                            contentType: "video",
                            platform: platform,
                            channelId: root.node.channelId,
                            channelName: channelName,
                            displayName: root.node.displayName,
                            connectionKey: root.node.connectionKey,
                            isLive: true
                        }, true)  // insertFirst = video on top/left
                    }
                }
            }

            Component {
                id: videoPaneComponent
                VideoPane {
                    platform: root.node ? root.node.platform : ""
                    channelId: root.node ? root.node.channelName || root.node.channelId : ""

                    onCloseRequested: root.removeRequested(root.node.id)
                }
            }

            // DropArea MUST be outside DropZoneOverlay (which has visible toggle)
            // Otherwise DropArea can't receive events when overlay is invisible
            DropArea {
                id: dropArea
                anchors.fill: parent
                keys: ["streamchat/pane", "streamchat/tab"]

                onEntered: function(drag) {
                    dropOverlay.active = true
                }

                onPositionChanged: function(drag) {
                    dropOverlay.zone = dropOverlay.detectZone(drag.x, drag.y)
                }

                onExited: {
                    dropOverlay.zone = "none"
                    dropOverlay.active = false
                }

                onDropped: function(drop) {
                    let zone = dropOverlay.zone

                    // Check for tab drop first (more specific)
                    let isTabDrop = false
                    let isPaneDrop = false
                    for (let i = 0; i < drop.keys.length; i++) {
                        if (drop.keys[i] === "streamchat/tab") isTabDrop = true
                        if (drop.keys[i] === "streamchat/pane") isPaneDrop = true
                    }

                    if (isPaneDrop) {
                        // Pane drag - existing behavior
                        let sourcePaneId = drop.getDataAsString("paneId")

                        if (zone === "center") {
                            // Replace - swap pane contents
                            if (root.splitContainer) {
                                root.splitContainer.swapPanes(sourcePaneId, root.node.id)
                            }
                        } else if (zone !== "none") {
                            // Split in the indicated direction
                            let direction = (zone === "left" || zone === "right") ? "horizontal" : "vertical"
                            let insertFirst = (zone === "left" || zone === "top")

                            if (root.splitContainer) {
                                root.splitContainer.splitWithDrop(root.node.id, direction, insertFirst, sourcePaneId)
                            }
                        }
                    } else if (isTabDrop && zone !== "none") {
                        // Tab drag - get data from splitContainer (mimeData doesn't work for internal drags)
                        let tabData = root.splitContainer ? root.splitContainer.pendingTabDrop : null
                        if (!tabData) {
                            console.log("ERROR: No pendingTabDrop data!")
                            dropOverlay.zone = "none"
                            dropOverlay.active = false
                            drop.accept()
                            return
                        }

                        let platform = tabData.platform || "twitch"
                        let displayName = tabData.displayName || "Chat"
                        let channelId = tabData.channelId || ""
                        let channelName = tabData.channelName || channelId
                        let isLive = tabData.isLive || false
                        let accountId = tabData.accountId || 0

                        let platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
                        let connectionKey = platformNum + ":" + channelId + ":" + accountId

                        let newPaneData = {
                            contentType: "chat",
                            connectionKey: connectionKey,
                            displayName: displayName,
                            platform: platform,
                            channelId: channelId,
                            channelName: channelName,
                            isLive: isLive,
                            accountId: accountId
                        }

                        if (zone === "center") {
                            // Replace current pane content
                            let node = root.node
                            if (node) {
                                node.contentType = newPaneData.contentType
                                node.connectionKey = newPaneData.connectionKey
                                node.displayName = newPaneData.displayName
                                node.platform = newPaneData.platform
                                node.channelId = newPaneData.channelId
                                node.channelName = newPaneData.channelName
                                node.isLive = newPaneData.isLive
                                node.accountId = newPaneData.accountId
                                if (root.splitContainer) {
                                    root.splitContainer.splitTreeChanged()
                                }
                            }
                        } else {
                            let direction = (zone === "left" || zone === "right") ? "horizontal" : "vertical"
                            let insertFirst = (zone === "left" || zone === "top")
                            root.splitRequested(root.node.id, direction, newPaneData, insertFirst)
                        }
                    }

                    dropOverlay.zone = "none"
                    dropOverlay.active = false
                    drop.accept()
                }
            }

            // Drop zone overlay for visual feedback (on top of DropArea)
            DropZoneOverlay {
                id: dropOverlay
                anchors.fill: parent
                active: dropArea.containsDrag
                zone: "none"
            }
        }
    }

    // Branch node - two children with resize handle
    Component {
        id: branchComponent
        Item {
            id: branchItem

            property bool isHorizontal: root.node && root.node.direction === "horizontal"
            property real ratio: root.node ? root.node.splitRatio : 0.5

            // First child (left or top) - use Loader to break recursion
            Loader {
                id: childALoader
                source: "SplitNodeView.qml"

                x: 0
                y: 0
                width: branchItem.isHorizontal ? (parent.width * branchItem.ratio - 3) : parent.width
                height: branchItem.isHorizontal ? parent.height : (parent.height * branchItem.ratio - 3)

                onLoaded: {
                    item.node = Qt.binding(function() { return root.node ? root.node.childA : null })
                    item.splitContainer = Qt.binding(function() { return root.splitContainer })
                }
            }

            Connections {
                target: childALoader.item
                function onSplitRequested(nodeId, direction, newPaneData, insertFirst) {
                    root.splitRequested(nodeId, direction, newPaneData, insertFirst)
                }
                function onRemoveRequested(nodeId) {
                    root.removeRequested(nodeId)
                }
                function onRatioUpdated(nodeId, newRatio) {
                    root.ratioUpdated(nodeId, newRatio)
                }
            }

            // Resize handle
            DragHandle {
                id: handle
                isHorizontal: branchItem.isHorizontal
                currentRatio: branchItem.ratio

                x: branchItem.isHorizontal ? (parent.width * branchItem.ratio - 3) : 0
                y: branchItem.isHorizontal ? 0 : (parent.height * branchItem.ratio - 3)

                onRatioChanged: function(newRatio) {
                    if (root.node) {
                        root.ratioUpdated(root.node.id, newRatio)
                    }
                }
            }

            // Second child (right or bottom) - use Loader to break recursion
            Loader {
                id: childBLoader
                source: "SplitNodeView.qml"

                x: branchItem.isHorizontal ? (parent.width * branchItem.ratio + 3) : 0
                y: branchItem.isHorizontal ? 0 : (parent.height * branchItem.ratio + 3)
                width: branchItem.isHorizontal ? (parent.width * (1 - branchItem.ratio) - 3) : parent.width
                height: branchItem.isHorizontal ? parent.height : (parent.height * (1 - branchItem.ratio) - 3)

                onLoaded: {
                    item.node = Qt.binding(function() { return root.node ? root.node.childB : null })
                    item.splitContainer = Qt.binding(function() { return root.splitContainer })
                }
            }

            Connections {
                target: childBLoader.item
                function onSplitRequested(nodeId, direction, newPaneData, insertFirst) {
                    root.splitRequested(nodeId, direction, newPaneData, insertFirst)
                }
                function onRemoveRequested(nodeId) {
                    root.removeRequested(nodeId)
                }
                function onRatioUpdated(nodeId, newRatio) {
                    root.ratioUpdated(nodeId, newRatio)
                }
            }
        }
    }
}
