#ifndef SPLIT_TREE_H
#define SPLIT_TREE_H

#include <QHash>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>
#include "core/models/view_key.h"

enum class SplitDirection {
    None,       // Leaf node (single pane)
    Horizontal, // Side-by-side (left/right)
    Vertical    // Top-bottom
};

enum class DropZone {
    None,
    Left,
    Right,
    Top,
    Bottom,
    Center
};

struct SplitNodeData {
    QUuid id;
    SplitDirection direction = SplitDirection::None;

    // For branch nodes (direction != None)
    QUuid childA;  // Left or top child
    QUuid childB;  // Right or bottom child
    double splitRatio = 0.5;

    // For leaf nodes (direction == None)
    ViewKey view;

    bool isLeaf() const { return direction == SplitDirection::None; }
    bool isBranch() const { return direction != SplitDirection::None; }

    QJsonObject toJson() const;
};

class SplitTree {
public:
    SplitTree() = default;

    // Check if tree has content
    bool isEmpty() const { return m_rootId.isNull(); }
    bool hasRoot() const { return !m_rootId.isNull(); }

    // Root access
    QUuid rootId() const { return m_rootId; }
    void setRootId(const QUuid& id) { m_rootId = id; }

    // Node access
    bool hasNode(const QUuid& id) const { return m_nodes.contains(id); }
    SplitNodeData* node(const QUuid& id);
    const SplitNodeData* node(const QUuid& id) const;

    // Node creation
    QUuid createLeaf(const ViewKey& view);
    QUuid createBranch(SplitDirection dir, const QUuid& childA, const QUuid& childB, double ratio = 0.5);

    // Tree modification
    void removeNode(const QUuid& id);
    void replaceNode(const QUuid& oldId, const QUuid& newId);
    // Removes a leaf; its sibling takes the place of their branch. False for the only leaf.
    bool removeLeaf(const QUuid& id);
    void insertNode(const QUuid& id, const SplitNodeData& data);

    // Find parent of a node
    QUuid findParent(const QUuid& childId) const;

    // Find all leaf nodes
    QList<QUuid> allLeaves() const;

    // Views of all leaves, in the same order
    QList<ViewKey> views() const;
    QUuid leafWith(const ViewKey& view) const;  // Null if there is none
    // The view that stands for the whole tree where only one fits, e.g. when a tab moves to another window
    ViewKey mainView() const;

    // Moves all views of a channel to its new key. False if there are none.
    bool replaceChannel(const ConnectionKey& oldKey, const ConnectionKey& newKey);

    // Clear the tree
    void clear();

    // Serialization
    QJsonObject toJson() const;
    static SplitTree fromJson(const QJsonObject& json);

private:
    QUuid m_rootId;
    QHash<QUuid, SplitNodeData> m_nodes;
};

#endif // SPLIT_TREE_H
