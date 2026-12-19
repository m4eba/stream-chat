#include "split_tree.h"
#include <QSet>
#include <cmath>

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
        obj["contentType"] = contentType == PaneContentType::Video ? "video"
            : contentType == PaneContentType::Query ? "query" : "chat";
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
        node.contentType = contentTypeForKey(node.connectionKey,
            contentTypeStr == "video" ? PaneContentType::Video : PaneContentType::Chat);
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
    node.contentType = contentTypeForKey(key, contentType);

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

bool SplitTree::removeLeaf(const QUuid& id)
{
    const QUuid parentId = findParent(id);
    if (parentId.isNull()) return false;
    const auto* parent = node(parentId);
    replaceNode(parentId, parent->childA == id ? parent->childB : parent->childA);
    removeNode(id);
    removeNode(parentId);
    return true;
}

QList<QUuid> SplitTree::allLeaves() const
{
    QList<QUuid> leaves;
    QList<QUuid> pending{m_rootId};
    QSet<QUuid> visited;
    while (!pending.isEmpty()) {
        const QUuid id = pending.takeLast();
        if (visited.contains(id)) continue;
        visited.insert(id);
        const auto* current = node(id);
        if (!current) continue;
        if (current->isLeaf()) {
            leaves.append(id);
        } else {
            pending.append(current->childB);
            pending.append(current->childA);
        }
    }
    return leaves;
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

    if (json["version"].toInt(1) != 1 || !json["nodes"].isArray()) return tree;
    const auto nodes = json["nodes"].toArray();
    if (nodes.size() > 1024) return tree;
    tree.m_rootId = QUuid::fromString(json["rootId"].toString());
    if (tree.m_rootId.isNull()) return SplitTree();

    for (const auto& value : nodes) {
        if (!value.isObject()) return SplitTree();
        const auto object = value.toObject();
        const QString type = object["type"].toString();
        if (type != "leaf" && type != "branch") return SplitTree();
        SplitNodeData data = SplitNodeData::fromJson(object);
        if (data.id.isNull() || tree.hasNode(data.id)) return SplitTree();
        if (data.isBranch()) {
            const QString direction = object["direction"].toString();
            if ((direction != "horizontal" && direction != "vertical") ||
                !std::isfinite(data.splitRatio) || data.splitRatio <= 0 ||
                data.splitRatio >= 1) return SplitTree();
        } else {
            const int platform = object["platform"].toInt(-1);
            if (platform < 0 || platform > static_cast<int>(PlatformType::YouTube))
                return SplitTree();
        }
        tree.m_nodes.insert(data.id, data);
    }

    QSet<QUuid> visited;
    QList<QUuid> pending{tree.m_rootId};
    while (!pending.isEmpty()) {
        const QUuid id = pending.takeLast();
        if (!tree.hasNode(id) || visited.contains(id)) return SplitTree();
        visited.insert(id);
        const auto* data = tree.node(id);
        if (data->isBranch()) {
            pending.append(data->childA);
            pending.append(data->childB);
        }
    }
    // Ignore detached nodes left over from previous layout edits.
    for (const auto& id : tree.m_nodes.keys()) {
        if (!visited.contains(id)) tree.m_nodes.remove(id);
    }
    return tree;
}
