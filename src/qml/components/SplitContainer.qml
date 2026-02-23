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

    // ========== Per-Tab Split Trees ==========
    // Each tab has its own split layout
    property int currentTabId: -1
    property var splitTreesPerTab: ({})  // Map: tabId -> splitTree JSON

    // Hide video textures when drawers are open (OpenGL z-order fix)
    property bool hideVideoTextures: false

    // Update tree nodes when tab live status changes
    Connections {
        target: Bridge
        function onTabsChanged() {
            if (!splitTree) return
            let tabs = Bridge.tabs
            let updated = false
            // Update isLive for all leaf nodes based on current tab data
            function updateLiveStatus(node) {
                if (!node) return
                if (node.type === "leaf" && node.channelId) {
                    for (let i = 0; i < tabs.length; i++) {
                        if (tabs[i].channelId === node.channelId) {
                            if (node.isLive !== tabs[i].isLive) {
                                node.isLive = tabs[i].isLive
                                updated = true
                            }
                            break
                        }
                    }
                } else if (node.type === "branch") {
                    updateLiveStatus(node.childA)
                    updateLiveStatus(node.childB)
                }
            }
            updateLiveStatus(splitTree)
            if (updated) {
                // Force QML re-render
                splitTree = JSON.parse(JSON.stringify(splitTree))
            }
        }
    }

    // Load split layouts from persistent storage
    function loadFromStorage() {
        let data = Bridge.getSetting("splitLayoutData")
        if (data && data.length > 0) {
            try {
                splitTreesPerTab = JSON.parse(data)
                console.log("Loaded split layouts from storage: " + Object.keys(splitTreesPerTab).length + " tabs")
            } catch (e) {
                console.log("Failed to parse split layout data: " + e)
                splitTreesPerTab = {}
            }
        }
    }

    // Save split layouts to persistent storage
    function saveToStorage() {
        // Save current tree first
        if (currentTabId >= 0 && splitTree) {
            splitTreesPerTab[currentTabId] = JSON.stringify(splitTree)
        }
        let data = JSON.stringify(splitTreesPerTab)
        Bridge.setSetting("splitLayoutData", data)
        console.log("Saved split layouts to storage: " + Object.keys(splitTreesPerTab).length + " tabs")
    }

    // Debounced save timer - saves 500ms after last change
    Timer {
        id: saveTimer
        interval: 500
        onTriggered: saveToStorage()
    }

    // Call this to schedule a save
    function scheduleSave() {
        saveTimer.restart()
    }

    // Override splitTreeChanged to also schedule save
    onSplitTreeChanged: {
        scheduleSave()
    }

    // ========== Split Tree Structure ==========
    // Tree nodes are either:
    // - Leaf: { type: "leaf", id, contentType, connectionKey, displayName, platform, channelId, channelName, isLive, accountId }
    // - Branch: { type: "branch", id, direction, splitRatio, childA, childB }
    property var splitTree: null
    property int nodeIdCounter: 0

    // Save current tree and switch to new tab
    function switchToTab(tabId, tabData) {
        console.log("switchToTab: from " + currentTabId + " to " + tabId)

        // Save current tab's tree
        if (currentTabId >= 0 && splitTree) {
            splitTreesPerTab[currentTabId] = JSON.stringify(splitTree)
            console.log("  saved tree for tab " + currentTabId + ": " + splitTreesPerTab[currentTabId].substring(0, 100))
        }

        currentTabId = tabId

        // Load or create tree for new tab
        if (splitTreesPerTab[tabId]) {
            console.log("  loading saved tree for tab " + tabId)
            splitTree = JSON.parse(splitTreesPerTab[tabId])
        } else if (tabData) {
            console.log("  creating new tree for tab " + tabId)
            // Create initial single-pane tree for this tab
            setFromTab(tabData)
        } else {
            console.log("  no data, clearing tree")
            splitTree = null
        }
    }

    // Save current tab's tree (call before app exit or tab close)
    function saveCurrentTree() {
        if (currentTabId >= 0 && splitTree) {
            splitTreesPerTab[currentTabId] = JSON.stringify(splitTree)
        }
    }

    // Remove a tab's saved tree
    function removeTabTree(tabId) {
        delete splitTreesPerTab[tabId]
    }

    // Get a tab's split tree (for drag operations)
    function getTabTree(tabId) {
        // If it's the current tab, return the live tree
        if (tabId === currentTabId && splitTree) {
            return JSON.parse(JSON.stringify(splitTree))  // Deep clone
        }
        // Otherwise, get from saved trees
        if (splitTreesPerTab[tabId]) {
            return JSON.parse(splitTreesPerTab[tabId])
        }
        return null
    }

    // Can panes be closed? (Only if more than one pane exists)
    property bool canClosePanes: countLeaves(splitTree) > 1

    // Auto-detect orientation for new splits
    property bool isLandscape: width > height

    // ========== Drag State ==========
    property bool dragging: false
    property string dragNodeId: ""
    property string dragNodeDisplayName: ""
    property real dragGhostX: 0
    property real dragGhostY: 0

    // Tab drag data (set by main.qml when dragging tabs)
    property var pendingTabDrop: null

    function startDrag(nodeId) {
        dragging = true
        dragNodeId = nodeId
        // Get display name from the node
        var node = findNode(splitTree, nodeId)
        dragNodeDisplayName = node ? (node.displayName || "Pane") : "Pane"
    }

    function endDrag() {
        dragging = false
        dragNodeId = ""
        dragNodeDisplayName = ""
    }

    function dropDrag() {
        // Trigger the drop on the ghost (which has Drag.active)
        console.log("dropDrag called, dragNodeId=" + dragNodeId)
        paneDragGhost.Drag.drop()
    }

    function updateDragPosition(globalX, globalY) {
        var localPos = root.mapFromGlobal(globalX, globalY)
        dragGhostX = localPos.x
        dragGhostY = localPos.y
        console.log("updateDragPosition: global=" + globalX + "," + globalY + " local=" + dragGhostX + "," + dragGhostY + " dragging=" + dragging)
    }

    function setTabDragData(tabData) {
        pendingTabDrop = tabData
    }

    function clearTabDragData() {
        pendingTabDrop = null
    }

    // ========== Tree Utility Functions ==========

    function generateId() {
        return "node_" + (++nodeIdCounter)
    }

    function createLeafNode(paneData) {
        return {
            type: "leaf",
            id: generateId(),
            contentType: paneData.contentType || "chat",
            connectionKey: paneData.connectionKey || "",
            displayName: paneData.displayName || "",
            platform: paneData.platform || "twitch",
            channelId: paneData.channelId || "",
            channelName: paneData.channelName || paneData.channelId || "",
            isLive: paneData.isLive || false,
            accountId: paneData.accountId || 0
        }
    }

    function createBranchNode(direction, childA, childB, ratio) {
        return {
            type: "branch",
            id: generateId(),
            direction: direction,  // "horizontal" or "vertical"
            splitRatio: ratio !== undefined ? ratio : 0.5,
            childA: childA,
            childB: childB
        }
    }

    // Deep clone a node and its children
    function cloneNode(node) {
        if (!node) return null
        if (node.type === "leaf") {
            return {
                type: "leaf",
                id: generateId(),  // New ID for clone
                contentType: node.contentType,
                connectionKey: node.connectionKey,
                displayName: node.displayName,
                platform: node.platform,
                channelId: node.channelId,
                channelName: node.channelName,
                isLive: node.isLive,
                accountId: node.accountId
            }
        } else {
            return {
                type: "branch",
                id: generateId(),
                direction: node.direction,
                splitRatio: node.splitRatio,
                childA: cloneNode(node.childA),
                childB: cloneNode(node.childB)
            }
        }
    }

    // Find a node by ID
    function findNode(tree, nodeId) {
        if (!tree) return null
        if (tree.id === nodeId) return tree
        if (tree.type === "branch") {
            let found = findNode(tree.childA, nodeId)
            if (found) return found
            return findNode(tree.childB, nodeId)
        }
        return null
    }

    // Find parent of a node
    function findParent(tree, nodeId, parent) {
        if (!tree) return null
        if (tree.id === nodeId) return parent
        if (tree.type === "branch") {
            let found = findParent(tree.childA, nodeId, tree)
            if (found) return found
            return findParent(tree.childB, nodeId, tree)
        }
        return null
    }

    // Count leaf nodes
    function countLeaves(tree) {
        if (!tree) return 0
        if (tree.type === "leaf") return 1
        return countLeaves(tree.childA) + countLeaves(tree.childB)
    }

    // Get all leaf nodes
    function getAllLeaves(tree, leaves) {
        if (!tree) return
        if (!leaves) leaves = []
        if (tree.type === "leaf") {
            leaves.push(tree)
        } else {
            getAllLeaves(tree.childA, leaves)
            getAllLeaves(tree.childB, leaves)
        }
        return leaves
    }

    // Replace a node in the tree (mutates in place, returns new root if root changed)
    function replaceNodeInTree(tree, oldId, newNode) {
        if (!tree) return newNode
        if (tree.id === oldId) return newNode

        if (tree.type === "branch") {
            if (tree.childA && tree.childA.id === oldId) {
                tree.childA = newNode
            } else if (tree.childB && tree.childB.id === oldId) {
                tree.childB = newNode
            } else {
                replaceNodeInTree(tree.childA, oldId, newNode)
                replaceNodeInTree(tree.childB, oldId, newNode)
            }
        }
        return tree
    }

    // Update split ratio for a branch node
    function updateRatio(nodeId, newRatio) {
        let node = findNode(splitTree, nodeId)
        if (node && node.type === "branch") {
            node.splitRatio = newRatio
            // Force QML to detect the change by re-assigning the tree
            splitTree = JSON.parse(JSON.stringify(splitTree))
        }
    }

    // ========== Tree Operations ==========

    // Split a pane into two
    function splitPane(nodeId, direction, newPaneData, insertFirst) {
        let node = findNode(splitTree, nodeId)
        if (!node || node.type !== "leaf") {
            console.log("Cannot split: node not found or not a leaf")
            return
        }

        // Create new leaf for the new pane
        let newLeaf = createLeafNode(newPaneData)

        // Create branch with old node and new leaf
        let childA = insertFirst ? newLeaf : cloneNode(node)
        let childB = insertFirst ? cloneNode(node) : newLeaf

        let branch = createBranchNode(direction, childA, childB, 0.5)

        // Replace old node with branch
        if (splitTree.id === nodeId) {
            // Replacing root
            splitTree = branch
        } else {
            replaceNodeInTree(splitTree, nodeId, branch)
            // Force QML to detect change by reassigning the tree (deep clone)
            splitTree = JSON.parse(JSON.stringify(splitTree))
        }

        console.log("Split pane " + nodeId + " " + direction + ", new leaf: " + newLeaf.id)
    }

    // Split a pane with an entire tree (for tab drag with existing split layout)
    function splitPaneWithTree(nodeId, direction, newTree, insertFirst) {
        let node = findNode(splitTree, nodeId)
        if (!node || node.type !== "leaf") {
            console.log("Cannot split with tree: node not found or not a leaf")
            return
        }

        // Regenerate IDs in the new tree to avoid conflicts
        let clonedTree = cloneNode(newTree)

        // Create branch with old node and the new tree
        let childA = insertFirst ? clonedTree : cloneNode(node)
        let childB = insertFirst ? cloneNode(node) : clonedTree

        let branch = createBranchNode(direction, childA, childB, 0.5)

        // Replace old node with branch
        if (splitTree.id === nodeId) {
            splitTree = branch
        } else {
            replaceNodeInTree(splitTree, nodeId, branch)
            splitTree = JSON.parse(JSON.stringify(splitTree))
        }

        console.log("Split pane " + nodeId + " " + direction + " with tree")
    }

    // Remove a pane (collapse parent branch)
    function removePane(nodeId) {
        if (!splitTree || splitTree.type === "leaf") {
            console.log("Cannot remove: only one pane remaining")
            return
        }

        let parent = findParent(splitTree, nodeId, null)
        if (!parent) {
            // nodeId is root - can't remove if it's the only pane
            if (splitTree.id === nodeId && splitTree.type === "leaf") {
                console.log("Cannot remove: only one pane remaining")
                return
            }
            // If root is branch, find which child to remove
            if (splitTree.type === "branch") {
                if (splitTree.childA && splitTree.childA.id === nodeId) {
                    splitTree = splitTree.childB
                } else if (splitTree.childB && splitTree.childB.id === nodeId) {
                    splitTree = splitTree.childA
                }
            }
        } else {
            // Get sibling
            let sibling = (parent.childA && parent.childA.id === nodeId) ? parent.childB : parent.childA

            // Replace parent with sibling
            let grandparent = findParent(splitTree, parent.id, null)
            if (!grandparent) {
                // Parent is root
                splitTree = sibling
            } else {
                replaceNodeInTree(splitTree, parent.id, sibling)
                // Force QML to detect change by reassigning the tree
                splitTree = JSON.parse(JSON.stringify(splitTree))
            }
        }

        console.log("Removed pane " + nodeId)
    }

    // Replace a node with an entire tree (for center drop of tab with split layout)
    function replaceNodeWithTree(nodeId, newTree) {
        if (!newTree) {
            console.log("Cannot replace: no tree provided")
            return
        }

        // Clone the tree with new IDs
        let clonedTree = cloneNode(newTree)

        if (splitTree.id === nodeId) {
            // Replacing root
            splitTree = clonedTree
        } else {
            replaceNodeInTree(splitTree, nodeId, clonedTree)
            splitTree = JSON.parse(JSON.stringify(splitTree))
        }
        console.log("Replaced node " + nodeId + " with tree")
    }

    // Replace a node's content with new pane data (triggers proper QML re-render)
    function replaceNodeContent(nodeId, newPaneData) {
        let node = findNode(splitTree, nodeId)
        if (!node || node.type !== "leaf") {
            console.log("Cannot replace: node not found or not a leaf")
            return
        }

        node.contentType = newPaneData.contentType || "chat"
        node.connectionKey = newPaneData.connectionKey || ""
        node.displayName = newPaneData.displayName || ""
        node.platform = newPaneData.platform || "twitch"
        node.channelId = newPaneData.channelId || ""
        node.channelName = newPaneData.channelName || newPaneData.channelId || ""
        node.isLive = newPaneData.isLive || false
        node.accountId = newPaneData.accountId || 0

        // Force QML to detect change by reassigning the tree
        splitTree = JSON.parse(JSON.stringify(splitTree))
        console.log("Replaced node " + nodeId + " content with " + newPaneData.displayName)
    }

    // Swap contents of two panes
    function swapPanes(nodeIdA, nodeIdB) {
        let nodeA = findNode(splitTree, nodeIdA)
        let nodeB = findNode(splitTree, nodeIdB)

        if (!nodeA || !nodeB || nodeA.type !== "leaf" || nodeB.type !== "leaf") {
            console.log("Cannot swap: nodes not found or not leaves")
            return
        }

        // Swap content properties
        let temp = {
            contentType: nodeA.contentType,
            connectionKey: nodeA.connectionKey,
            displayName: nodeA.displayName,
            platform: nodeA.platform,
            channelId: nodeA.channelId,
            channelName: nodeA.channelName,
            isLive: nodeA.isLive,
            accountId: nodeA.accountId
        }

        nodeA.contentType = nodeB.contentType
        nodeA.connectionKey = nodeB.connectionKey
        nodeA.displayName = nodeB.displayName
        nodeA.platform = nodeB.platform
        nodeA.channelId = nodeB.channelId
        nodeA.channelName = nodeB.channelName
        nodeA.isLive = nodeB.isLive
        nodeA.accountId = nodeB.accountId

        nodeB.contentType = temp.contentType
        nodeB.connectionKey = temp.connectionKey
        nodeB.displayName = temp.displayName
        nodeB.platform = temp.platform
        nodeB.channelId = temp.channelId
        nodeB.channelName = temp.channelName
        nodeB.isLive = temp.isLive
        nodeB.accountId = temp.accountId

        // Force QML to detect change by reassigning the tree
        splitTree = JSON.parse(JSON.stringify(splitTree))
        console.log("Swapped panes " + nodeIdA + " and " + nodeIdB)
    }

    // Split with content from a dropped pane
    function splitWithDrop(targetNodeId, direction, insertFirst, sourceNodeId) {
        let sourceNode = findNode(splitTree, sourceNodeId)
        if (!sourceNode || sourceNode.type !== "leaf") {
            console.log("Source node not found for drop")
            return
        }

        // Get source data before removing
        let sourceData = {
            contentType: sourceNode.contentType,
            connectionKey: sourceNode.connectionKey,
            displayName: sourceNode.displayName,
            platform: sourceNode.platform,
            channelId: sourceNode.channelId,
            channelName: sourceNode.channelName,
            isLive: sourceNode.isLive,
            accountId: sourceNode.accountId
        }

        // Remove source pane first
        removePane(sourceNodeId)

        // Now split target with source data
        splitPane(targetNodeId, direction, sourceData, insertFirst)
    }

    // ========== Public API ==========

    // Set tree from tab data (single pane)
    function setFromTab(tabData) {
        if (!tabData) {
            splitTree = null
            splitTreeChanged()
            return
        }

        let platform = tabData.platform || "twitch"
        let platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
        let connectionKey = platformNum + ":" + (tabData.channelId || "") + ":" + (tabData.accountId || 0)

        splitTree = createLeafNode({
            contentType: "chat",
            connectionKey: connectionKey,
            displayName: tabData.displayName || "Chat",
            platform: platform,
            channelId: tabData.channelId || "",
            channelName: tabData.channelName || tabData.channelId || "",
            isLive: tabData.isLive || false,
            accountId: tabData.accountId || 0
        })

        splitTreeChanged()
    }

    // Add a pane (splits the last pane)
    function addPane(tabData) {
        if (!tabData) return

        let platform = tabData.platform || "twitch"
        let platformNum = platform === "twitch" ? 0 : platform === "kick" ? 1 : 2
        let connectionKey = platformNum + ":" + (tabData.channelId || "") + ":" + (tabData.accountId || 0)

        // Check if already exists
        let leaves = getAllLeaves(splitTree, [])
        for (let i = 0; i < leaves.length; i++) {
            if (leaves[i].connectionKey === connectionKey) {
                console.log("Pane already exists for: " + connectionKey)
                return
            }
        }

        if (!splitTree) {
            // First pane
            setFromTab(tabData)
            return
        }

        // Find last leaf and split it
        let lastLeaf = leaves[leaves.length - 1]
        let direction = isLandscape ? "horizontal" : "vertical"

        splitPane(lastLeaf.id, direction, {
            contentType: "chat",
            connectionKey: connectionKey,
            displayName: tabData.displayName || "Chat",
            platform: platform,
            channelId: tabData.channelId || "",
            channelName: tabData.channelName || tabData.channelId || "",
            isLive: tabData.isLive || false,
            accountId: tabData.accountId || 0
        }, false)
    }

    // Clear all panes
    function clearPanes() {
        splitTree = null
        splitTreeChanged()
    }

    // ========== Video Player Pool ==========
    // Players persist across tree restructures - only destroyed when explicitly released

    property var videoPlayerMap: ({})  // channelKey -> player component instance

    // Pre-load the VideoPlayerPooled component
    Component {
        id: videoPlayerComponent
        VideoPlayerPooled {}
    }

    // Get or create a video player for a channel
    function getVideoPlayer(platform, channelId) {
        let key = platform + ":" + channelId

        if (videoPlayerMap[key]) {
            return videoPlayerMap[key]
        }

        // Create new player using pre-loaded component
        let player = videoPlayerComponent.createObject(videoPlayerPoolContainer, {
            "platform": platform,
            "channelId": channelId
        })

        if (player) {
            videoPlayerMap[key] = player
            return player
        }
        return null
    }

    // Release a video player (cleanup if no longer used)
    function releaseVideoPlayer(platform, channelId) {
        let key = platform + ":" + channelId
        let player = videoPlayerMap[key]
        if (player) {
            // Check if any other pane still uses this player
            let stillInUse = false
            function checkUsage(node) {
                if (!node) return
                if (node.type === "leaf" && node.contentType === "video" &&
                    node.platform === platform && (node.channelName === channelId || node.channelId === channelId)) {
                    stillInUse = true
                } else if (node.type === "branch") {
                    checkUsage(node.childA)
                    checkUsage(node.childB)
                }
            }
            checkUsage(splitTree)

            if (!stillInUse) {
                player.stop()
                player.destroy()
                delete videoPlayerMap[key]
            }
        }
    }

    // Container for pooled video players (invisible, just holds the objects)
    Item {
        id: videoPlayerPoolContainer
        visible: false
    }

    // ========== UI Rendering ==========

    // Main split view renderer
    SplitNodeView {
        id: mainSplitView
        anchors.fill: parent
        node: root.splitTree
        splitContainer: root
        hideVideoTextures: root.hideVideoTextures

        onSplitRequested: function(nodeId, direction, newPaneData, insertFirst) {
            root.splitPane(nodeId, direction, newPaneData, insertFirst)
        }

        onRemoveRequested: function(nodeId) {
            root.removePane(nodeId)
        }

        onRatioUpdated: function(nodeId, newRatio) {
            root.updateRatio(nodeId, newRatio)
        }
    }

    // Empty state
    ColumnLayout {
        anchors.centerIn: parent
        spacing: 8
        visible: !root.splitTree

        Label {
            text: "Select a channel"
            color: "#71717a"
            font.pixelSize: 16
            Layout.alignment: Qt.AlignHCenter
        }
    }

    // ========== Gesture Handling ==========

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

    // ========== Pane Drag Ghost ==========
    // Follows finger during pane drag, enables DropArea detection
    Rectangle {
        id: paneDragGhost
        width: 120
        height: 32
        radius: 4
        color: "#6495ED"
        visible: root.dragging
        z: 1000
        x: root.dragGhostX - width / 2
        y: root.dragGhostY - height / 2

        // Qt Quick Drag - DropAreas detect this
        Drag.active: root.dragging
        Drag.keys: ["streamchat/pane"]
        Drag.mimeData: ({ "paneId": root.dragNodeId })
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2

        Label {
            anchors.centerIn: parent
            text: root.dragNodeDisplayName
            color: "white"
            font.pixelSize: 13
            elide: Text.ElideRight
            width: parent.width - 16
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
