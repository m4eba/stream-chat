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

    // Hide video textures when drawers are open (OpenGL z-order fix)
    property bool hideVideoTextures: false

    readonly property bool makesRoom: node !== null && splitContainer !== null
        && splitContainer.messageBoxColumn !== null && splitContainer.messageBoxColumn.id === node.id

    // Signals for tree modifications
    signal splitRequested(string nodeId, string direction, var newPaneData, bool insertFirst)
    signal removeRequested(string nodeId)
    signal ratioUpdated(string nodeId, real newRatio)

    // Render based on node type
    Loader {
        id: contentLoader
        anchors.fill: parent
        anchors.bottomMargin: root.makesRoom ? root.splitContainer.coveredHeight : 0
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

            SwipeArea {
                anchors.fill: parent
                // Not where the header and the resize handles are dragged
                anchors.topMargin: root.splitContainer.showHeaders ? 32 : 12
                anchors.bottomMargin: 12
                onSwiped: (up) => root.splitContainer.swiped(up)
            }

            Component {
                id: chatPaneComponent
                ChatPane {
                    paneId: root.node ? root.node.id : ""
                    connectionKey: root.node ? root.node.connectionKey : ""
                    displayName: root.node ? root.node.displayName : ""
                    isLive: root.node !== null && Bridge.liveChannels.includes(platform + ":" + channelId)
                    canClose: root.splitContainer ? root.splitContainer.canClosePanes : false
                    platform: root.node ? root.node.platform : "twitch"
                    channelId: root.node ? root.node.channelId : ""
                    channelName: root.node ? root.node.channelName : ""

                    fontSize: Bridge.chatFontSize
                    emoteSize: Bridge.emoteSizePixels
                    showBadges: Bridge.showBadges
                    showDeletedMessages: Bridge.showDeletedMessages
                    canReply: Bridge.loggedInPlatforms.includes(platform)
                    marked: root.splitContainer !== null && root.splitContainer.isMarked(connectionKey)
                    showHeader: root.splitContainer === null || root.splitContainer.showHeaders
                    // Elsewhere the message box is always there
                    showWriteButton: root.splitContainer !== null && root.splitContainer.isLandscape

                    // Pass splitContainer for drag coordination
                    splitContainer: root.splitContainer

                    onCopyRequested: (text) => Bridge.copyText(text)
                    onSelected: root.splitContainer.selectedChatKey = connectionKey
                    onWriteRequested: root.splitContainer.writeRequested(connectionKey)
                    onReplyRequested: function(messageId, author) {
                        root.splitContainer.selectedChatKey = connectionKey
                        root.splitContainer.replyRequested(messageId, author)
                    }
                    onCloseRequested: root.removeRequested(root.node.id)
                    onVideoRequested: function(platform, channelName) {
                        root.splitContainer.addPaneOnTop({
                            contentType: "video",
                            platform: platform,
                            channelId: root.node.channelId,
                            channelName: channelName,
                            displayName: root.node.displayName,
                            connectionKey: root.node.connectionKey,
                            isLive: true
                        })
                    }

                    // Pane drag handling - update ghost position
                    onPaneDragStarted: function(paneId, globalX, globalY) {
                        console.log("onPaneDragStarted signal received: " + paneId + " at " + globalX + "," + globalY)
                        if (root.splitContainer) {
                            root.splitContainer.updateDragPosition(globalX, globalY)
                        }
                    }
                    onPaneDragPositionChanged: function(globalX, globalY) {
                        if (root.splitContainer) {
                            root.splitContainer.updateDragPosition(globalX, globalY)
                        }
                    }
                    onPaneDragEnded: {
                        console.log("onPaneDragEnded signal received")
                    }
                }
            }

            Component {
                id: videoPaneComponent
                VideoPane {
                    paneId: root.node ? root.node.id : ""
                    platform: root.node ? root.node.platform : ""
                    channelId: root.node ? root.node.channelName || root.node.channelId : ""

                    // Pass splitContainer for drag coordination
                    splitContainer: root.splitContainer

                    partlyCovered: root.splitContainer !== null && root.splitContainer.tight
                        && root.splitContainer.isLandscape

                    showHeader: root.splitContainer === null || root.splitContainer.showHeaders
                    volume: root.splitContainer ? root.splitContainer.videoVolume(platform, channelId) : 1
                    onVolumeRequested: (volume) => root.splitContainer.setVideoVolume(platform, channelId, volume)

                    // Hide video texture when drawers are open (OpenGL z-order fix)
                    hideVideoTexture: root.hideVideoTextures

                    onCloseRequested: root.removeRequested(root.node.id)

                    // Pane drag handling - update ghost position
                    onPaneDragStarted: function(paneId, globalX, globalY) {
                        if (root.splitContainer) {
                            root.splitContainer.updateDragPosition(globalX, globalY)
                        }
                    }
                    onPaneDragPositionChanged: function(globalX, globalY) {
                        if (root.splitContainer) {
                            root.splitContainer.updateDragPosition(globalX, globalY)
                        }
                    }
                    onPaneDragEnded: {
                        // Drag ended
                    }
                }
            }

            // DropArea MUST be outside DropZoneOverlay (which has visible toggle)
            // Otherwise DropArea can't receive events when overlay is invisible
            DropArea {
                id: dropArea
                anchors.fill: parent
                keys: ["streamchat/pane", "streamchat/tab"]

                onEntered: function(drag) {
                    // Don't show drop overlay on the pane being dragged
                    let isDraggingSelf = root.splitContainer && root.splitContainer.dragNodeId === root.node.id
                    dropOverlay.active = !isDraggingSelf
                }

                onPositionChanged: function(drag) {
                    // Don't update zone if this is the pane being dragged
                    let isDraggingSelf = root.splitContainer && root.splitContainer.dragNodeId === root.node.id
                    if (!isDraggingSelf) {
                        dropOverlay.zone = dropOverlay.detectZone(drag.x, drag.y)
                    }
                }

                onExited: {
                    dropOverlay.zone = "none"
                    dropOverlay.active = false
                }

                onDropped: function(drop) {
                    let zone = dropOverlay.zone
                    console.log("onDropped: zone=" + zone + " keys=" + JSON.stringify(drop.keys))

                    // Check for tab drop first (more specific)
                    let isTabDrop = false
                    let isPaneDrop = false
                    for (let i = 0; i < drop.keys.length; i++) {
                        if (drop.keys[i] === "streamchat/tab") isTabDrop = true
                        if (drop.keys[i] === "streamchat/pane") isPaneDrop = true
                    }
                    console.log("onDropped: isTabDrop=" + isTabDrop + " isPaneDrop=" + isPaneDrop)

                    if (isPaneDrop) {
                        // Pane drag - get paneId from splitContainer (mimeData doesn't work for internal drags)
                        let sourcePaneId = root.splitContainer ? root.splitContainer.dragNodeId : ""
                        console.log("Pane drop: sourcePaneId=" + sourcePaneId + " targetId=" + root.node.id + " zone=" + zone)

                        // Prevent self-drop
                        if (sourcePaneId === root.node.id) {
                            console.log("Ignoring self-drop")
                            dropOverlay.zone = "none"
                            dropOverlay.active = false
                            drop.accept()
                            return
                        }

                        if (zone === "center") {
                            // Replace - swap pane contents
                            if (root.splitContainer && sourcePaneId) {
                                root.splitContainer.swapPanes(sourcePaneId, root.node.id)
                            }
                        } else if (zone !== "none" && sourcePaneId) {
                            // Split in the indicated direction
                            let direction = root.splitContainer.splitDirection(zone === "left" || zone === "right")
                            let insertFirst = (zone === "left" || zone === "top")

                            if (root.splitContainer) {
                                root.splitContainer.splitWithDrop(root.node.id, direction, insertFirst, sourcePaneId)
                            }
                        }
                    } else if (isTabDrop && zone !== "none") {
                        // Tab drag - get data from splitContainer (mimeData doesn't work for internal drags)
                        let tabData = root.splitContainer ? root.splitContainer.pendingTabDrop : null
                        console.log("Tab drop: zone=" + zone + " tabData=" + (tabData ? "exists" : "null"))
                        if (!tabData) {
                            console.log("ERROR: No pendingTabDrop data!")
                            dropOverlay.zone = "none"
                            dropOverlay.active = false
                            drop.accept()
                            return
                        }

                        // Check if tab has a split tree to merge
                        let tabTree = tabData.splitTree
                        console.log("Tab drop: tabTree=" + (tabTree ? "exists" : "null") + " zone=" + zone)

                        if (tabTree && zone === "center") {
                            // Tab has a split layout and dropped on center - replace with entire tree
                            console.log("Replacing pane " + root.node.id + " with tab tree")
                            if (root.splitContainer) {
                                root.splitContainer.replaceNodeWithTree(root.node.id, tabTree)
                            }
                        } else if (tabTree && zone !== "center") {
                            // Tab has a split layout - merge entire tree as sibling
                            let direction = root.splitContainer.splitDirection(zone === "left" || zone === "right")
                            let insertFirst = (zone === "left" || zone === "top")
                            console.log("Merging tab tree into pane " + root.node.id)
                            if (root.splitContainer) {
                                root.splitContainer.splitPaneWithTree(root.node.id, direction, tabTree, insertFirst)
                            }
                        } else {
                            // Single pane or center drop - extract data from tree's first leaf if available
                            let sourceData = tabData
                            if (tabTree) {
                                // Get first leaf from tree
                                let firstLeaf = tabTree
                                while (firstLeaf && firstLeaf.type === "branch") {
                                    firstLeaf = firstLeaf.childA
                                }
                                if (firstLeaf && firstLeaf.type === "leaf") {
                                    sourceData = firstLeaf
                                    console.log("Using first leaf from tree: " + firstLeaf.displayName)
                                }
                            }

                            let platform = sourceData.platform || "twitch"
                            let displayName = sourceData.displayName || "Chat"
                            let channelId = sourceData.channelId || ""
                            let channelName = sourceData.channelName || channelId
                            let isLive = sourceData.isLive || false
                            let accountId = sourceData.accountId || 0
                            let connectionKey = sourceData.connectionKey || ""

                            // Build connectionKey if not present
                            if (!connectionKey) {
                                let platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
                                connectionKey = platformNum + ":" + channelId + ":" + accountId
                            }

                            let newPaneData = {
                                contentType: sourceData.contentType || "chat",
                                connectionKey: connectionKey,
                                displayName: displayName,
                                platform: platform,
                                channelId: channelId,
                                channelName: channelName,
                                isLive: isLive,
                                accountId: accountId
                            }

                            if (zone === "center") {
                                // Replace current pane content using proper function
                                console.log("Replacing pane " + root.node.id + " with " + newPaneData.displayName)
                                if (root.splitContainer && root.node) {
                                    root.splitContainer.replaceNodeContent(root.node.id, newPaneData)
                                }
                            } else {
                                let direction = root.splitContainer.splitDirection(zone === "left" || zone === "right")
                                let insertFirst = (zone === "left" || zone === "top")
                                root.splitRequested(root.node.id, direction, newPaneData, insertFirst)
                            }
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
                readonly property bool inChatColumn: root.splitContainer !== null
                    && root.splitContainer.isChatColumn(root.node)
                anchors.fill: parent
                active: dropArea.containsDrag
                canStack: root.splitContainer === null || !root.splitContainer.isLandscape || inChatColumn
                canSplitSideways: !inChatColumn
                zone: "none"
            }
        }
    }

    // Branch node - two children with resize handle
    Component {
        id: branchComponent
        Item {
            id: branchItem

            property bool isHorizontal: {
                if (root.splitContainer && root.splitContainer.isLandscape) {
                    return !root.splitContainer.isChatColumn(root.node)
                }
                return root.node !== null && root.node.direction === "horizontal"
            }
            property real ratio: {
                if (!root.node) return 0.5
                return isHorizontal || !root.splitContainer ? root.node.splitRatio
                    : root.splitContainer.stackRatio(root.node, width, height)
            }

            // First child (left or top) - use Loader to break recursion
            Loader {
                id: childALoader
                visible: branchItem.ratio > 0
                source: "SplitNodeView.qml"

                x: 0
                y: 0
                width: branchItem.isHorizontal ? (parent.width * branchItem.ratio - 3) : parent.width
                height: branchItem.isHorizontal ? parent.height : (parent.height * branchItem.ratio - 3)

                onLoaded: {
                    item.node = Qt.binding(function() { return root.node ? root.node.childA : null })
                    item.splitContainer = Qt.binding(function() { return root.splitContainer })
                    item.hideVideoTextures = Qt.binding(function() { return root.hideVideoTextures })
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

            // Second child (right or bottom) - use Loader to break recursion
            Loader {
                id: childBLoader
                visible: branchItem.ratio < 1
                source: "SplitNodeView.qml"

                x: branchItem.isHorizontal ? (parent.width * branchItem.ratio + 3) : 0
                y: branchItem.isHorizontal ? 0 : (parent.height * branchItem.ratio + 3)
                width: branchItem.isHorizontal ? (parent.width * (1 - branchItem.ratio) - 3) : parent.width
                height: branchItem.isHorizontal ? parent.height : (parent.height * (1 - branchItem.ratio) - 3)

                onLoaded: {
                    item.node = Qt.binding(function() { return root.node ? root.node.childB : null })
                    item.splitContainer = Qt.binding(function() { return root.splitContainer })
                    item.hideVideoTextures = Qt.binding(function() { return root.hideVideoTextures })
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

            // Resize handle - declared LAST so it renders on top and receives touch events
            DragHandle {
                id: handle
                visible: branchItem.ratio > 0 && branchItem.ratio < 1
                z: 1000  // Ensure handle is above everything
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
        }
    }
}
