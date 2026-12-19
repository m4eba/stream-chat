#include "split_container.h"
#include "services/chat_tab_manager.h"
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcSplit, "ui.split")

SplitContainer::SplitContainer(QWidget* parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Update header visibility when tab is renamed
    connect(ChatTabManager::instance(), &ChatTabManager::tabUpdated,
            this, &SplitContainer::onTabUpdated);
    connect(ChatTabManager::instance(), &ChatTabManager::tabSplitChanged, this, [this](int dbId) {
        if (dbId != m_currentTabId) return;
        const auto* tab = ChatTabManager::instance()->tab(dbId);
        if (tab && tab->splitTree.toJson() != m_tree.toJson()) loadSplitTree(tab->splitTree);
    });
}

void SplitContainer::setEmptyStateWidget(QWidget* widget)
{
    m_emptyState = widget;
    if (m_emptyState) {
        m_emptyState->setParent(this);
        m_emptyState->hide();
    }
}

bool SplitContainer::isSplitMode() const
{
    return m_tree.allLeaves().size() > 1;
}

bool SplitContainer::shouldShowHeaders() const
{
    // Always show headers so channel name is visible
    return true;
}

void SplitContainer::setCurrentTab(int dbId)
{
    qCDebug(lcSplit) << "setCurrentTab:" << dbId;
    m_currentTabId = dbId;

    // Hide current content
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
        m_contentWidget = nullptr;
    }

    // Clear existing split widgets
    clearSplitWidgets();
    m_tree.clear();

    if (dbId < 0) {
        // No tab selected - show empty state
        qCDebug(lcSplit) << "  -> No tab selected, showing empty state";
        if (m_emptyState) {
            m_contentWidget = m_emptyState;
            m_layout->addWidget(m_emptyState, 1);
            m_emptyState->show();
        }
        return;
    }

    // Load the tab's split tree from ChatTabManager
    const ChatTab* tab = ChatTabManager::instance()->tab(dbId);
    if (!tab || !tab->splitTree.hasRoot()) {
        // No tree data - show empty state
        qCDebug(lcSplit) << "  -> Tab not found or no split tree:" << (tab ? "tab exists" : "tab null")
                         << (tab && tab->splitTree.hasRoot() ? "has root" : "no root");
        if (m_emptyState) {
            m_contentWidget = m_emptyState;
            m_layout->addWidget(m_emptyState, 1);
            m_emptyState->show();
        }
        return;
    }

    // Load and display the tree
    qCDebug(lcSplit) << "  -> Loading split tree with" << tab->splitTree.allLeaves().size() << "leaves";
    m_tree = tab->splitTree;
    rebuildSplitView();

    // Set header visibility based on leaf count
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }
}

void SplitContainer::loadSplitTree(const SplitTree& tree)
{
    if (tree.isEmpty()) {
        // Empty tree - show empty state
        if (m_contentWidget) {
            m_layout->removeWidget(m_contentWidget);
            m_contentWidget->hide();
            m_contentWidget = nullptr;
        }
        clearSplitWidgets();
        m_tree.clear();
        if (m_emptyState) {
            m_contentWidget = m_emptyState;
            m_layout->addWidget(m_emptyState, 1);
            m_emptyState->show();
        }
        return;
    }

    // Hide current content
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
        m_contentWidget = nullptr;
    }

    // Clear existing and load new tree
    clearSplitWidgets();
    m_tree = tree;

    // Rebuild
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }
}

QStringList SplitContainer::paneChannelNames() const
{
    QStringList names;
    if (!m_tree.hasRoot()) return names;

    // Depth-first traversal: childA (left/top) before childB (right/bottom)
    QList<QUuid> stack;
    stack.append(m_tree.rootId());
    while (!stack.isEmpty()) {
        QUuid id = stack.takeLast();
        const SplitNodeData* data = m_tree.node(id);
        if (!data) continue;
        if (data->isLeaf()) {
            SplitPane* pane = m_panes.value(id);
            if (pane) names.append(pane->channelName());
        } else {
            // Push childB first so childA is processed first (stack is LIFO)
            stack.append(data->childB);
            stack.append(data->childA);
        }
    }
    return names;
}

void SplitContainer::clearSplitWidgets()
{
    if (m_contentWidget && (m_panes.values().contains(static_cast<SplitPane*>(m_contentWidget)) ||
                            m_nodes.values().contains(static_cast<SplitNode*>(m_contentWidget)))) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget = nullptr;
    }

    for (auto* pane : m_panes) {
        pane->deleteLater();
    }
    m_panes.clear();

    for (auto* node : m_nodes) {
        node->deleteLater();
    }
    m_nodes.clear();
}

void SplitContainer::rebuildSplitView()
{
    // Clear old widgets from layout
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
    }

    clearSplitWidgets();

    if (!m_tree.hasRoot()) {
        m_contentWidget = nullptr;
        return;
    }

    // Build widget tree
    m_contentWidget = buildWidgetForNode(m_tree.rootId());
    if (m_contentWidget) {
        m_layout->addWidget(m_contentWidget);
        m_contentWidget->show();
    }
}

QWidget* SplitContainer::buildWidgetForNode(const QUuid& nodeId)
{
    const SplitNodeData* data = m_tree.node(nodeId);
    if (!data) {
        return nullptr;
    }

    if (data->isLeaf()) {
        // Get channel name from cache
        Channel channel = ChatTabManager::instance()->getChannelForConnection(data->connectionKey);
        QString channelName = channel.displayName().isEmpty() ? channel.name() : channel.displayName();
        if (channelName.isEmpty()) {
            channelName = data->connectionKey.channelId;
        }
        return createPane(nodeId, data->connectionKey, channelName, data->contentType);
    } else {
        SplitNode* node = createNode(nodeId, data->direction);

        QWidget* first = buildWidgetForNode(data->childA);
        QWidget* second = buildWidgetForNode(data->childB);

        if (first) {
            node->setFirstWidget(first);
        }
        if (second) {
            node->setSecondWidget(second);
        }

        node->setSplitRatio(data->splitRatio);
        return node;
    }
}

SplitPane* SplitContainer::createPane(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName,
                                       PaneContentType contentType)
{
    SplitPane* pane = new SplitPane(nodeId, key, channelName, contentType, this);

    connect(pane, &SplitPane::closeRequested, this, &SplitContainer::onPaneCloseRequested);
    connect(pane, &SplitPane::playRequested, this, &SplitContainer::openInPlayerRequested);
    connect(pane, &SplitPane::splitRequested, this, &SplitContainer::onPaneSplitRequested);
    connect(pane, &SplitPane::replaceRequested, this, &SplitContainer::onPaneReplaceRequested);
    connect(pane, &SplitPane::tabMergeRequested, this, &SplitContainer::onTabMergeRequested);
    connect(pane, &SplitPane::dragStarted, this, &SplitContainer::onPaneDragStarted);
    connect(pane, &SplitPane::dragCompletedWithMove, this, &SplitContainer::onPaneDragCompletedWithMove);
    connect(pane, &SplitPane::queryChanged, this, &SplitContainer::onPaneQueryChanged);

    m_panes[nodeId] = pane;
    return pane;
}

void SplitContainer::updatePaneLiveStatus(const ConnectionKey& key, bool isLive)
{
    for (auto* pane : m_panes) {
        if (pane->connectionKey() == key) {
            pane->setLive(isLive);
        }
    }
}

SplitNode* SplitContainer::createNode(const QUuid& nodeId, SplitDirection direction)
{
    SplitNode* node = new SplitNode(nodeId, direction, this);

    connect(node, &SplitNode::splitRatioChanged, this, &SplitContainer::onSplitRatioChanged);

    m_nodes[nodeId] = node;
    return node;
}

void SplitContainer::onTabUpdated(int dbId)
{
    // Update header visibility if this is the current tab
    if (dbId == m_currentTabId) {
        bool showHeaders = shouldShowHeaders();
        for (auto* pane : m_panes) {
            pane->setHeaderVisible(showHeaders);
        }
    }
}

void SplitContainer::onPaneCloseRequested(const QUuid& nodeId)
{
    SplitPane* pane = m_panes.value(nodeId, nullptr);
    if (!pane) {
        return;
    }

    ConnectionKey key = pane->connectionKey();
    QString channelName = pane->channelName();

    // Find parent
    QUuid parentId = m_tree.findParent(nodeId);

    if (parentId.isNull()) {
        // This is the root (only pane) - emit signal to close the tab
        emit paneReturnedToTabBar(key, channelName);
        clearSplitWidgets();
        m_tree.clear();
        m_contentWidget = nullptr;
        emit lastPaneClosed(m_currentTabId);
        return;
    }

    // Get sibling
    const SplitNodeData* parentData = m_tree.node(parentId);
    QUuid siblingId = (parentData->childA == nodeId) ? parentData->childB : parentData->childA;

    // Replace parent with sibling in grandparent (or make sibling new root)
    QUuid grandparentId = m_tree.findParent(parentId);

    if (grandparentId.isNull()) {
        // Parent is root, sibling becomes new root
        m_tree.setRootId(siblingId);
    } else {
        // Update grandparent's child reference
        SplitNodeData* grandparentData = m_tree.node(grandparentId);
        if (grandparentData->childA == parentId) {
            grandparentData->childA = siblingId;
        } else {
            grandparentData->childB = siblingId;
        }
    }

    // Remove the closed node and parent branch
    m_tree.removeNode(nodeId);
    m_tree.removeNode(parentId);

    // Emit signal to return closed pane to tab bar
    emit paneReturnedToTabBar(key, channelName);

    // Rebuild the view
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction,
                                           const ConnectionKey& newKey, const QString& newChannelName,
                                           bool insertFirst, const QUuid& sourceNodeId,
                                           PaneContentType contentType)
{
    // If source pane exists, remove it first (pane-to-pane drag)
    if (!sourceNodeId.isNull() && m_panes.contains(sourceNodeId)) {
        qCDebug(lcSplit) << "Removing source pane before split:" << sourceNodeId.toString();
        // Use close logic but don't emit paneReturnedToTabBar
        SplitPane* sourcePane = m_panes.value(sourceNodeId);
        Q_UNUSED(sourcePane);
        QUuid parentId = m_tree.findParent(sourceNodeId);

        if (parentId.isNull()) {
            // Source is the root - can't remove it if it's also the target
            // This shouldn't happen in normal usage
        } else {
            // Get sibling
            const SplitNodeData* parentData = m_tree.node(parentId);
            QUuid siblingId = (parentData->childA == sourceNodeId) ? parentData->childB : parentData->childA;

            // Replace parent with sibling
            QUuid grandparentId = m_tree.findParent(parentId);
            if (grandparentId.isNull()) {
                m_tree.setRootId(siblingId);
            } else {
                SplitNodeData* grandparentData = m_tree.node(grandparentId);
                if (grandparentData->childA == parentId) {
                    grandparentData->childA = siblingId;
                } else {
                    grandparentData->childB = siblingId;
                }
            }
            m_tree.removeNode(sourceNodeId);
            m_tree.removeNode(parentId);
        }
    }

    // Cache channel info for lookup during rebuild
    ChatTabManager::instance()->cacheChannelForConnection(newKey, newChannelName);

    // Create new leaf for the dropped content with content type
    QUuid newLeafId = m_tree.createLeaf(newKey, contentType);

    // Create new branch
    QUuid childA = insertFirst ? newLeafId : nodeId;
    QUuid childB = insertFirst ? nodeId : newLeafId;
    QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);

    // Replace the old node with the new branch
    m_tree.replaceNode(nodeId, branchId);

    // Rebuild
    rebuildSplitView();

    // All panes should now show headers
    for (auto* pane : m_panes) {
        pane->setHeaderVisible(true);
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneReplaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName,
                                             const QUuid& sourceNodeId, PaneContentType contentType)
{
    SplitPane* oldPane = m_panes.value(nodeId, nullptr);
    if (!oldPane) {
        return;
    }

    // Get old connection info to return to tab bar
    ConnectionKey oldKey = oldPane->connectionKey();
    QString oldChannelName = oldPane->channelName();

    // If source pane exists and is different from target, remove it first
    if (!sourceNodeId.isNull() && sourceNodeId != nodeId && m_panes.contains(sourceNodeId)) {
        qCDebug(lcSplit) << "Removing source pane before replace:" << sourceNodeId.toString();
        QUuid parentId = m_tree.findParent(sourceNodeId);

        if (!parentId.isNull()) {
            const SplitNodeData* parentData = m_tree.node(parentId);
            QUuid siblingId = (parentData->childA == sourceNodeId) ? parentData->childB : parentData->childA;

            QUuid grandparentId = m_tree.findParent(parentId);
            if (grandparentId.isNull()) {
                m_tree.setRootId(siblingId);
            } else {
                SplitNodeData* grandparentData = m_tree.node(grandparentId);
                if (grandparentData->childA == parentId) {
                    grandparentData->childA = siblingId;
                } else {
                    grandparentData->childB = siblingId;
                }
            }
            m_tree.removeNode(sourceNodeId);
            m_tree.removeNode(parentId);
        }
    }

    // Cache channel info for lookup during rebuild
    ChatTabManager::instance()->cacheChannelForConnection(newKey, newChannelName);

    // Update the node data
    SplitNodeData* data = m_tree.node(nodeId);
    if (data) {
        data->connectionKey = newKey;
        data->contentType = contentTypeForKey(newKey, contentType);
    }

    // Emit signal to return old pane to tab bar
    emit paneReturnedToTabBar(oldKey, oldChannelName);

    // Rebuild
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onTabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst)
{
    // Get the source tab's split tree
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* sourceTab = manager->tab(sourceTabDbId);
    if (!sourceTab || sourceTab->splitTree.isEmpty()) {
        return;
    }

    // Deep copy the source tree into our tree
    SplitTree& sourceTree = const_cast<SplitTree&>(sourceTab->splitTree);
    QUuid sourceRootId = sourceTree.rootId();

    // Copy all nodes from source tree to our tree
    QList<QUuid> nodesToCopy;
    nodesToCopy.append(sourceRootId);
    while (!nodesToCopy.isEmpty()) {
        QUuid id = nodesToCopy.takeFirst();
        const SplitNodeData* srcNode = sourceTree.node(id);
        if (!srcNode) continue;

        // Create a copy in our tree
        SplitNodeData nodeCopy = *srcNode;
        m_tree.insertNode(id, nodeCopy);

        if (!srcNode->isLeaf()) {
            nodesToCopy.append(srcNode->childA);
            nodesToCopy.append(srcNode->childB);
        }
    }

    // Create a branch that combines the current node with the source tree's root
    QUuid childA = insertFirst ? sourceRootId : nodeId;
    QUuid childB = insertFirst ? nodeId : sourceRootId;
    QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);

    // Replace the current node with the new branch in the parent
    m_tree.replaceNode(nodeId, branchId);

    // Rebuild
    rebuildSplitView();

    // All panes should show headers now
    for (auto* pane : m_panes) {
        pane->setHeaderVisible(true);
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();

    // Notify that the source tab should be closed
    emit tabConsumed(sourceTabDbId);
}

void SplitContainer::onPaneDragStarted(const QUuid& nodeId)
{
    Q_UNUSED(nodeId)
}

void SplitContainer::onPaneDragCompletedWithMove(const QUuid& nodeId)
{
    // Pane was successfully moved to another window - remove it from this container
    qCDebug(lcSplit) << "Pane drag completed with move:" << nodeId.toString();
    removePaneByNodeId(nodeId);
}

void SplitContainer::onSplitRatioChanged(const QUuid& nodeId, double ratio)
{
    SplitNodeData* data = m_tree.node(nodeId);
    if (data) {
        data->splitRatio = ratio;
        emit splitLayoutChanged();
    }
}

void SplitContainer::onPaneQueryChanged(const QUuid& nodeId, const ConnectionKey& newKey)
{
    if (SplitNodeData* data = m_tree.node(nodeId)) {
        data->connectionKey = newKey;
        emit splitLayoutChanged();
        emit splitStructureChanged();  // The tab is named after the query
    }
}

void SplitContainer::removePaneByConnection(const ConnectionKey& key)
{
    // Find pane with matching connection
    QUuid targetNodeId;
    for (auto it = m_panes.constBegin(); it != m_panes.constEnd(); ++it) {
        if (it.value()->connectionKey() == key) {
            targetNodeId = it.key();
            break;
        }
    }

    if (targetNodeId.isNull()) {
        return;
    }

    // Use existing close logic (but don't emit paneReturnedToTabBar since it's becoming a tab)
    SplitPane* pane = m_panes.value(targetNodeId, nullptr);
    if (!pane) {
        return;
    }

    // Find parent
    QUuid parentId = m_tree.findParent(targetNodeId);

    if (parentId.isNull()) {
        // This is the root (only pane) - just clear the tree
        clearSplitWidgets();
        m_tree.clear();
        m_contentWidget = nullptr;
        emit lastPaneClosed(m_currentTabId);
        return;
    }

    // Get sibling
    const SplitNodeData* parentData = m_tree.node(parentId);
    QUuid siblingId = (parentData->childA == targetNodeId) ? parentData->childB : parentData->childA;

    // Replace parent with sibling in grandparent (or make sibling new root)
    QUuid grandparentId = m_tree.findParent(parentId);

    if (grandparentId.isNull()) {
        // Parent is root, sibling becomes new root
        m_tree.setRootId(siblingId);
    } else {
        // Update grandparent's child reference
        SplitNodeData* grandparentData = m_tree.node(grandparentId);
        if (grandparentData->childA == parentId) {
            grandparentData->childA = siblingId;
        } else {
            grandparentData->childB = siblingId;
        }
    }

    // Remove the closed node and parent branch
    m_tree.removeNode(targetNodeId);
    m_tree.removeNode(parentId);

    // Rebuild the view
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::removePaneByNodeId(const QUuid& nodeId)
{
    if (nodeId.isNull() || !m_panes.contains(nodeId)) {
        return;
    }

    qCDebug(lcSplit) << "removePaneByNodeId:" << nodeId.toString();

    // Find parent
    QUuid parentId = m_tree.findParent(nodeId);

    if (parentId.isNull()) {
        // This is the root (only pane) - just clear the tree
        clearSplitWidgets();
        m_tree.clear();
        m_contentWidget = nullptr;
        emit lastPaneClosed(m_currentTabId);
        return;
    }

    // Get sibling
    const SplitNodeData* parentData = m_tree.node(parentId);
    QUuid siblingId = (parentData->childA == nodeId) ? parentData->childB : parentData->childA;

    // Replace parent with sibling in grandparent (or make sibling new root)
    QUuid grandparentId = m_tree.findParent(parentId);

    if (grandparentId.isNull()) {
        // Parent is root, sibling becomes new root
        m_tree.setRootId(siblingId);
    } else {
        // Update grandparent's child reference
        SplitNodeData* grandparentData = m_tree.node(grandparentId);
        if (grandparentData->childA == parentId) {
            grandparentData->childA = siblingId;
        } else {
            grandparentData->childB = siblingId;
        }
    }

    // Remove the closed node and parent branch
    m_tree.removeNode(nodeId);
    m_tree.removeNode(parentId);

    // Rebuild the view
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(shouldShowHeaders());
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}
