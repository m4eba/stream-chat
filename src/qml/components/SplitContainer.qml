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
    property alias splitTree: treeModel.splitTree
    property alias nodeIdCounter: treeModel.nodeIdCounter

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

    SplitTreeModel { id: treeModel }

    function generateId() { return treeModel.generateId() }
    function createLeafNode(paneData) { return treeModel.createLeafNode(paneData) }
    function createBranchNode(direction, childA, childB, ratio) { return treeModel.createBranchNode(direction, childA, childB, ratio) }
    function cloneNode(node) { return treeModel.cloneNode(node) }
    function findNode(tree, nodeId) { return treeModel.findNode(tree, nodeId) }
    function findParent(tree, nodeId, parent) { return treeModel.findParent(tree, nodeId, parent) }
    function countLeaves(tree) { return treeModel.countLeaves(tree) }
    function getAllLeaves(tree, leaves) { return treeModel.getAllLeaves(tree, leaves) }
    function replaceNodeInTree(tree, oldId, newNode) { return treeModel.replaceNodeInTree(tree, oldId, newNode) }
    function updateRatio(nodeId, newRatio) { return treeModel.updateRatio(nodeId, newRatio) }
    function splitPane(nodeId, direction, newPaneData, insertFirst) { return treeModel.splitPane(nodeId, direction, newPaneData, insertFirst) }
    function splitPaneWithTree(nodeId, direction, newTree, insertFirst) { return treeModel.splitPaneWithTree(nodeId, direction, newTree, insertFirst) }
    function removePane(nodeId) { return treeModel.removePane(nodeId) }
    function replaceNodeWithTree(nodeId, newTree) { return treeModel.replaceNodeWithTree(nodeId, newTree) }
    function replaceNodeContent(nodeId, newPaneData) { return treeModel.replaceNodeContent(nodeId, newPaneData) }
    function swapPanes(nodeIdA, nodeIdB) { return treeModel.swapPanes(nodeIdA, nodeIdB) }
    function splitWithDrop(targetNodeId, direction, insertFirst, sourceNodeId) { return treeModel.splitWithDrop(targetNodeId, direction, insertFirst, sourceNodeId) }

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
