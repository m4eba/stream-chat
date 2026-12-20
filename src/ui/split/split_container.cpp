#include "split_container.h"
#include "services/chat_tab_manager.h"
#include <QLoggingCategory>
#include <algorithm>

Q_LOGGING_CATEGORY(lcSplit, "ui.split")

SplitContainer::SplitContainer(QWidget* parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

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

void SplitContainer::setCurrentTab(int dbId)
{
    qCDebug(lcSplit) << "setCurrentTab:" << dbId;
    const ChatTab* tab = ChatTabManager::instance()->tab(dbId);

    // A tab switch arrives here more than once. Building the same view again would restart its players.
    if (dbId >= 0 && dbId == m_currentTabId && m_contentWidget && m_contentWidget != m_emptyState
        && tab && tab->splitTree.toJson() == m_tree.toJson()) return;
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
}

QStringList SplitContainer::paneTitles() const
{
    QStringList titles;
    for (const QUuid& id : m_tree.allLeaves()) {
        if (const auto* pane = m_panes.value(id)) titles.append(pane->title());
    }
    return titles;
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
    for (auto* pane : m_panes) {
        pane->setCombined(isSplitMode());
        pane->setHeaderFloats(m_isFullScreen);
    }
}

void SplitContainer::setFullScreen(bool isFullScreen)
{
    m_isFullScreen = isFullScreen;
    unsetCursor();
    for (auto* pane : m_panes) pane->setHeaderFloats(isFullScreen);
}

void SplitContainer::showControlsAt(const QPoint& globalPos)
{
    unsetCursor();
    for (auto* pane : m_panes) pane->showHeader(pane->rect().contains(pane->mapFromGlobal(globalPos)));
}

void SplitContainer::hideControls()
{
    setCursor(Qt::BlankCursor);
    for (auto* pane : m_panes) pane->showHeader(false);
}

bool SplitContainer::keepsControlsAt(const QPoint& globalPos) const
{
    return std::any_of(m_panes.begin(), m_panes.end(), [&](auto* pane) { return pane->isHeaderAt(globalPos); });
}

QWidget* SplitContainer::buildWidgetForNode(const QUuid& nodeId)
{
    const SplitNodeData* data = m_tree.node(nodeId);
    if (!data) {
        return nullptr;
    }

    if (data->isLeaf()) {
        return createPane(nodeId, data->view);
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

SplitPane* SplitContainer::createPane(const QUuid& nodeId, const ViewKey& view)
{
    auto* pane = new SplitPane(nodeId, view, ChatTabManager::instance()->channelName(view.channel), this);

    connect(pane, &SplitPane::closeRequested, this, &SplitContainer::removePaneByNodeId);
    connect(pane, &SplitPane::viewChanged, this, &SplitContainer::onPaneViewChanged);
    connect(pane, &SplitPane::playRequested, this, &SplitContainer::openInPlayerRequested);
    connect(pane, &SplitPane::splitRequested, this, &SplitContainer::onPaneSplitRequested);
    connect(pane, &SplitPane::replaceRequested, this, &SplitContainer::onPaneReplaceRequested);
    connect(pane, &SplitPane::tabMergeRequested, this, &SplitContainer::onTabMergeRequested);
    connect(pane, &SplitPane::dragCompletedWithMove, this, &SplitContainer::onPaneDragCompletedWithMove);
    watchDrops(pane);

    m_panes[nodeId] = pane;
    return pane;
}

SplitNode* SplitContainer::createNode(const QUuid& nodeId, SplitDirection direction)
{
    SplitNode* node = new SplitNode(nodeId, direction, this);

    connect(node, &SplitNode::splitRatioChanged, this, &SplitContainer::onSplitRatioChanged);

    m_nodes[nodeId] = node;
    return node;
}

void SplitContainer::onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction, const DraggedView& dragged,
                                          bool insertFirst)
{
    // A pane dragged within this tab moves: take it out first
    if (!dragged.nodeId.isNull() && dragged.nodeId != nodeId) m_tree.removeLeaf(dragged.nodeId);
    // Without a target the pane goes next to all others
    const QUuid targetId = nodeId.isNull() ? m_tree.rootId() : nodeId;

    // Cache channel info for lookup during rebuild
    ChatTabManager::instance()->cacheChannel(dragged.view.channel, dragged.channelName);

    QUuid newLeafId = m_tree.createLeaf(dragged.view);

    // Create new branch
    QUuid childA = insertFirst ? newLeafId : targetId;
    QUuid childB = insertFirst ? targetId : newLeafId;
    QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);

    // Replace the old node with the new branch
    m_tree.replaceNode(targetId, branchId);

    // Rebuild
    rebuildSplitView();

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneReplaceRequested(const QUuid& nodeId, const DraggedView& dragged)
{
    if (!m_panes.contains(nodeId)) return;

    // A pane dragged within this tab moves: take it out first
    if (!dragged.nodeId.isNull() && dragged.nodeId != nodeId) m_tree.removeLeaf(dragged.nodeId);

    // Cache channel info for lookup during rebuild
    ChatTabManager::instance()->cacheChannel(dragged.view.channel, dragged.channelName);

    if (auto* data = m_tree.node(nodeId)) data->view = dragged.view;

    // Rebuild
    rebuildSplitView();

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneViewChanged(const QUuid& nodeId, const ViewKey& view)
{
    auto* data = m_tree.node(nodeId);
    if (!data || data->view == view) return;
    data->view = view;
    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onTabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst)
{
    if (sourceTabDbId == m_currentTabId) return;  // Dropped on itself

    // Get the source tab's split tree
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* sourceTab = manager->tab(sourceTabDbId);
    if (!sourceTab || sourceTab->splitTree.isEmpty()) {
        return;
    }

    // Deep copy the source tree into our tree
    SplitTree& sourceTree = const_cast<SplitTree&>(sourceTab->splitTree);
    QUuid sourceRootId = sourceTree.rootId();
    // Without a target the source goes next to all panes
    const QUuid targetId = nodeId.isNull() ? m_tree.rootId() : nodeId;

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
    QUuid childA = insertFirst ? sourceRootId : targetId;
    QUuid childB = insertFirst ? targetId : sourceRootId;
    QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);

    // Replace the current node with the new branch in the parent
    m_tree.replaceNode(targetId, branchId);

    // Rebuild
    rebuildSplitView();

    emit splitLayoutChanged();
    emit splitStructureChanged();

    // Notify that the source tab should be closed
    emit tabConsumed(sourceTabDbId);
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

void SplitContainer::removePaneByNodeId(const QUuid& nodeId)
{
    if (nodeId.isNull() || !m_panes.contains(nodeId)) {
        return;
    }

    qCDebug(lcSplit) << "removePaneByNodeId:" << nodeId.toString();

    if (!m_tree.removeLeaf(nodeId)) {
        // This was the only pane
        clearSplitWidgets();
        m_tree.clear();
        m_contentWidget = nullptr;
        emit lastPaneClosed(m_currentTabId);
        return;
    }

    // Rebuild the view
    rebuildSplitView();

    emit splitLayoutChanged();
    emit splitStructureChanged();
}
