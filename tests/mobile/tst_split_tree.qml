import QtQuick
import QtTest
import "../../src/qml/components" as Components

TestCase {
    name: "SplitTreeModel"
    Components.SplitTreeModel { id: model }

    function init() {
        model.splitTree = null
        model.nodeIdCounter = 0
    }
    function test_splitAndRemovePreservesContent() {
        let first = model.createLeafNode({ channelId: "668", platform: "kick" })
        model.splitTree = first
        model.splitPane(first.id, "horizontal", { channelId: "123", platform: "twitch" }, false)
        compare(model.countLeaves(model.splitTree), 2)
        let leaves = model.getAllLeaves(model.splitTree, [])
        compare(leaves[0].channelId, "668")
        compare(leaves[1].channelId, "123")
        model.removePane(leaves[1].id)
        compare(model.splitTree.type, "leaf")
        compare(model.splitTree.channelId, "668")
    }
    function test_clonesHaveDistinctIdentifiers() {
        let leaf = model.createLeafNode({ channelId: "668" })
        let clone = model.cloneNode(leaf)
        verify(leaf.id !== clone.id)
        compare(leaf.channelId, clone.channelId)
    }
    function test_restoredIdentifiersAreNotReused() {
        model.splitTree = { type: "leaf", id: "node_1", channelId: "restored" }
        let next = model.createLeafNode({ channelId: "new" })
        verify(next.id !== model.splitTree.id)
    }
    function test_videoGoesAboveAllChats() {
        verify(!model.hasVideo(null))
        compare(model.chats(null).length, 0)
        let first = model.createLeafNode({ channelId: "1" })
        model.splitTree = first
        model.splitPane(first.id, "horizontal", { channelId: "2" }, false)
        verify(!model.hasVideo(model.splitTree))
        model.addPaneOnTop({ contentType: "video", channelId: "2" })
        compare(model.splitTree.direction, "vertical")
        compare(model.splitTree.childA.contentType, "video")
        verify(model.hasVideo(model.splitTree))
        verify(!model.hasVideo(model.splitTree.childB))
        compare(model.chats(model.splitTree).map(chat => chat.channelId), ["1", "2"])
    }
    function test_chatColumnIsBesideTheVideo() {
        const chat = key => model.createLeafNode({ connectionKey: key })
        const video = () => model.createLeafNode({ contentType: "video", connectionKey: "a" })
        const branch = (a, b) => model.createBranchNode("vertical", a, b, 0.5)
        compare(model.chatColumn(video(), "a", 0, 800), null)
        const column = branch(chat("a"), chat("b"))
        compare(model.chatColumn(branch(video(), column), "b", 0, 800), { id: column.id, x: 403, width: 397 })
        const left = chat("a")
        compare(model.chatColumn(branch(left, branch(video(), chat("b"))), "a", 0, 800), { id: left.id, x: 0, width: 397 })
    }
    function test_swapAndRatio() {
        let left = model.createLeafNode({ channelId: "left" })
        let right = model.createLeafNode({ channelId: "right" })
        model.splitTree = model.createBranchNode("horizontal", left, right, 0.5)
        model.swapPanes(left.id, right.id)
        compare(model.findNode(model.splitTree, left.id).channelId, "right")
        compare(model.findNode(model.splitTree, right.id).channelId, "left")
        model.updateRatio(model.splitTree.id, 0.3)
        compare(model.splitTree.splitRatio, 0.3)
    }
}
