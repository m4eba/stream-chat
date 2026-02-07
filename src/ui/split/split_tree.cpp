#include "split_tree.h"

// SplitNodeData serialization

QJsonObject SplitNodeData::toJson() const
{
    QJsonObject obj;
    obj["id"] = id.toString();

    if (isLeaf()) {
        obj["type"] = "leaf";
        obj["platform"] = static_cast<int>(connectionKey.platform);
        obj["channelId"] = connectionKey.channelId;
        obj["accountId"] = connectionKey.accountId;
        obj["contentType"] = (contentType == PaneContentType::Video) ? "video" : "chat";
    } else {
        obj["type"] = "branch";
        obj["direction"] = (direction == SplitDirection::Horizontal) ? "horizontal" : "vertical";
        obj["childA"] = childA.toString();
        obj["childB"] = childB.toString();
        obj["splitRatio"] = splitRatio;
    }

    return obj;
}

SplitNodeData SplitNodeData::fromJson(const QJsonObject& json)
{
    SplitNodeData node;
    node.id = QUuid::fromString(json["id"].toString());

    QString type = json["type"].toString();
    if (type == "leaf") {
        node.direction = SplitDirection::None;
        node.connectionKey.platform = static_cast<PlatformType>(json["platform"].toInt());
        node.connectionKey.channelId = json["channelId"].toString();
        node.connectionKey.accountId = json["accountId"].toInt();
        QString contentTypeStr = json["contentType"].toString("chat");
        node.contentType = (contentTypeStr == "video") ? PaneContentType::Video : PaneContentType::Chat;
    } else {
        QString dir = json["direction"].toString();
        node.direction = (dir == "horizontal") ? SplitDirection::Horizontal : SplitDirection::Vertical;
        node.childA = QUuid::fromString(json["childA"].toString());
        node.childB = QUuid::fromString(json["childB"].toString());
        node.splitRatio = json["splitRatio"].toDouble(0.5);
    }

    return node;
}

// SplitTree implementation

SplitNodeData* SplitTree::node(const QUuid& id)
{
    auto it = m_nodes.find(id);
    if (it != m_nodes.end()) {
        return &it.value();
    }
    return nullptr;
}

const SplitNodeData* SplitTree::node(const QUuid& id) const
{
    auto it = m_nodes.find(id);
    if (it != m_nodes.end()) {
        return &it.value();
    }
    return nullptr;
}

QUuid SplitTree::createLeaf(const ConnectionKey& key, PaneContentType contentType)
{
    SplitNodeData node;
    node.id = QUuid::createUuid();
    node.direction = SplitDirection::None;
    node.connectionKey = key;
    node.contentType = contentType;

    m_nodes.insert(node.id, node);
    return node.id;
}

QUuid SplitTree::createBranch(SplitDirection dir, const QUuid& childA, const QUuid& childB, double ratio)
{
    SplitNodeData node;
    node.id = QUuid::createUuid();
    node.direction = dir;
    node.childA = childA;
    node.childB = childB;
    node.splitRatio = ratio;

    m_nodes.insert(node.id, node);
    return node.id;
}

void SplitTree::insertNode(const QUuid& id, const SplitNodeData& data)
{
    m_nodes.insert(id, data);
}

void SplitTree::removeNode(const QUuid& id)
{
    m_nodes.remove(id);
    if (m_rootId == id) {
        m_rootId = QUuid();
    }
}

void SplitTree::replaceNode(const QUuid& oldId, const QUuid& newId)
{
    // Update root if needed
    if (m_rootId == oldId) {
        m_rootId = newId;
    }

    // Update any parent references (but skip the newId node itself to avoid self-reference)
    for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it) {
        if (it.key() == newId) {
            continue;  // Don't update the new node's children
        }
        if (it->childA == oldId) {
            it->childA = newId;
        }
        if (it->childB == oldId) {
            it->childB = newId;
        }
    }
}

QUuid SplitTree::findParent(const QUuid& childId) const
{
    for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it) {
        if (it->isBranch() && (it->childA == childId || it->childB == childId)) {
            return it.key();
        }
    }
    return QUuid();
}

QList<QUuid> SplitTree::allLeaves() const
{
    QList<QUuid> leaves;
    if (hasRoot()) {
        collectLeaves(m_rootId, leaves);
    }
    return leaves;
}

void SplitTree::collectLeaves(const QUuid& nodeId, QList<QUuid>& leaves) const
{
    const SplitNodeData* n = node(nodeId);
    if (!n) return;

    if (n->isLeaf()) {
        leaves.append(nodeId);
    } else {
        collectLeaves(n->childA, leaves);
        collectLeaves(n->childB, leaves);
    }
}

void SplitTree::clear()
{
    m_nodes.clear();
    m_rootId = QUuid();
}

QJsonObject SplitTree::toJson() const
{
    QJsonObject obj;
    obj["version"] = 1;
    obj["rootId"] = m_rootId.toString();

    QJsonArray nodesArray;
    for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it) {
        nodesArray.append(it->toJson());
    }
    obj["nodes"] = nodesArray;

    return obj;
}

SplitTree SplitTree::fromJson(const QJsonObject& json)
{
    SplitTree tree;

    int version = json["version"].toInt(1);
    Q_UNUSED(version); // For future compatibility

    tree.m_rootId = QUuid::fromString(json["rootId"].toString());

    QJsonArray nodesArray = json["nodes"].toArray();
    for (const QJsonValue& val : nodesArray) {
        SplitNodeData node = SplitNodeData::fromJson(val.toObject());
        tree.m_nodes.insert(node.id, node);
    }

    return tree;
}
