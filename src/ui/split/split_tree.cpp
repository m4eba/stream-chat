#include "split_tree.h"
#include <QSet>
#include <algorithm>
#include <cmath>
#include <optional>

// SplitNodeData serialization

QJsonObject SplitNodeData::toJson() const
{
    QJsonObject obj;

    if (isLeaf()) {
        obj = view.toJson();
        obj["id"] = id.toString();
        obj["type"] = "leaf";
    } else {
        obj["id"] = id.toString();
        obj["type"] = "branch";
        obj["direction"] = (direction == SplitDirection::Horizontal) ? "horizontal" : "vertical";
        obj["childA"] = childA.toString();
        obj["childB"] = childB.toString();
        obj["splitRatio"] = splitRatio;
    }

    return obj;
}

// Versions before view types would connect to the chat of any channel they find in a layout, so
// only layouts they know keep their number. They leave the others alone.
static constexpr int CHANNELS_ONLY_VERSION = 1;
static constexpr int VERSION = 2;

static std::optional<SplitNodeData> nodeFromJson(const QJsonObject& json)
{
    SplitNodeData node;
    node.id = QUuid::fromString(json["id"].toString());
    if (node.id.isNull()) return std::nullopt;

    const QString type = json["type"].toString();
    if (type == "leaf") {
        const auto view = ViewKey::fromJson(json);
        if (!view) return std::nullopt;
        node.view = *view;
        return node;
    }

    const QString direction = json["direction"].toString();
    if (type != "branch" || (direction != "horizontal" && direction != "vertical")) return std::nullopt;
    node.direction = direction == "horizontal" ? SplitDirection::Horizontal : SplitDirection::Vertical;
    node.childA = QUuid::fromString(json["childA"].toString());
    node.childB = QUuid::fromString(json["childB"].toString());
    node.splitRatio = json["splitRatio"].toDouble(0.5);
    if (!std::isfinite(node.splitRatio) || node.splitRatio <= 0 || node.splitRatio >= 1) return std::nullopt;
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

QUuid SplitTree::createLeaf(const ViewKey& view)
{
    SplitNodeData node;
    node.id = QUuid::createUuid();
    node.direction = SplitDirection::None;
    node.view = view;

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

QList<ViewKey> SplitTree::views() const
{
    QList<ViewKey> views;
    for (const QUuid& id : allLeaves()) views.append(node(id)->view);
    return views;
}

QUuid SplitTree::leafWith(const ViewKey& view) const
{
    return allLeaves().value(views().indexOf(view));
}

ViewKey SplitTree::mainView() const
{
    const auto all = views();
    if (all.isEmpty()) return {};
    // Next to its chat a stream is mostly there for the chat
    const ViewKey chat = ViewKey::chat(all.first().channel);
    return all.first().isVideo() && all.contains(chat) ? chat : all.first();
}

bool SplitTree::replaceChannel(const ConnectionKey& oldKey, const ConnectionKey& newKey)
{
    bool replaced = false;
    for (SplitNodeData& node : m_nodes) {
        if (!node.isLeaf() || node.view.channel != oldKey) continue;
        node.view.channel = newKey;
        replaced = true;
    }
    return replaced;
}

void SplitTree::clear()
{
    m_nodes.clear();
    m_rootId = QUuid();
}

QJsonObject SplitTree::toJson() const
{
    QJsonObject obj;
    const auto all = views();
    const bool hasOnlyChannels = std::all_of(all.begin(), all.end(),
        [](const ViewKey& view) { return view.isChat() || view.isVideo(); });
    obj["version"] = hasOnlyChannels ? CHANNELS_ONLY_VERSION : VERSION;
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

    const int version = json["version"].toInt(CHANNELS_ONLY_VERSION);
    if (version < CHANNELS_ONLY_VERSION || version > VERSION || !json["nodes"].isArray()) return tree;
    const auto nodes = json["nodes"].toArray();
    if (nodes.size() > 1024) return tree;
    tree.m_rootId = QUuid::fromString(json["rootId"].toString());
    if (tree.m_rootId.isNull()) return SplitTree();

    for (const auto& value : nodes) {
        if (!value.isObject()) return SplitTree();
        const auto data = nodeFromJson(value.toObject());
        if (!data || tree.hasNode(data->id)) return SplitTree();
        tree.m_nodes.insert(data->id, *data);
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
