#include "split_container.h"
#include "services/chat_tab_manager.h"
#include "ui/chat_widget.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>
#include <QDataStream>
#include <cstdio>  // For fprintf

SplitContainer::SplitContainer(QWidget* parent)
    : QWidget(parent)
{
    setAcceptDrops(true);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
}

void SplitContainer::setChatWidget(int tabIndex, QWidget* widget)
{
    m_tabWidgets[tabIndex] = widget;
    fprintf(stderr, "[SplitContainer] setChatWidget: tabIndex=%d widget=%p\n", tabIndex, (void*)widget);

    // Connect to ChatWidget's drop signal for entering split mode
    ChatWidget* chatWidget = qobject_cast<ChatWidget*>(widget);
    if (chatWidget) {
        connect(chatWidget, &ChatWidget::dropReceived, this, [this, tabIndex](QDropEvent* event, DropZone zone) {
            fprintf(stderr, "[SplitContainer] dropReceived from ChatWidget, tabIndex=%d m_splitMode=%d zone=%d\n",
                    tabIndex, m_splitMode, static_cast<int>(zone));
            if (!m_splitMode) {
                handleDropFromChatWidget(event, zone, tabIndex);
            } else {
                fprintf(stderr, "[SplitContainer] Ignored drop - already in split mode\n");
            }
        });
    }

    // If this is the current tab, show it
    if (tabIndex == m_currentTabIndex && !m_splitMode) {
        if (m_contentWidget != widget) {
            if (m_contentWidget) {
                m_layout->removeWidget(m_contentWidget);
                m_contentWidget->hide();
            }
            m_contentWidget = widget;
            m_layout->addWidget(widget, 1);  // Stretch to fill available space
            widget->show();
        }
    }
}

QWidget* SplitContainer::chatWidget(int tabIndex) const
{
    return m_tabWidgets.value(tabIndex, nullptr);
}

void SplitContainer::removeChatWidget(int tabIndex)
{
    QWidget* widget = m_tabWidgets.take(tabIndex);
    if (widget && m_contentWidget == widget) {
        m_layout->removeWidget(widget);
        m_contentWidget = nullptr;
    }

    // Re-index: shift higher indices down by 1
    QHash<int, QWidget*> newMap;
    for (auto it = m_tabWidgets.begin(); it != m_tabWidgets.end(); ++it) {
        if (it.key() > tabIndex) {
            newMap.insert(it.key() - 1, it.value());
        } else {
            newMap.insert(it.key(), it.value());
        }
    }
    m_tabWidgets = newMap;
}

void SplitContainer::moveChatWidget(int from, int to)
{
    QHash<int, QWidget*> newMap;
    for (auto it = m_tabWidgets.begin(); it != m_tabWidgets.end(); ++it) {
        int oldIndex = it.key();
        int newIndex = oldIndex;

        if (oldIndex == from) {
            newIndex = to;
        } else if (from < to && oldIndex > from && oldIndex <= to) {
            newIndex = oldIndex - 1;
        } else if (from > to && oldIndex >= to && oldIndex < from) {
            newIndex = oldIndex + 1;
        }

        newMap.insert(newIndex, it.value());
    }
    m_tabWidgets = newMap;
}

void SplitContainer::setCurrentTab(int tabIndex)
{
    fprintf(stderr, "[SplitContainer] setCurrentTab: %d m_splitMode: %d\n", tabIndex, m_splitMode);

    m_currentTabIndex = tabIndex;

    // Get the tab's split tree from ChatTabManager
    const ChatTab* tab = ChatTabManager::instance()->tab(tabIndex);
    if (tab) {
        QList<QUuid> leaves = tab->splitTree.allLeaves();
        fprintf(stderr, "[SplitContainer] Tab %d has %lld leaves\n", tabIndex, (long long)leaves.size());

        if (leaves.size() > 1) {
            // Tab has a split - load and display it
            // First hide current single widget if showing
            if (!m_splitMode && m_contentWidget) {
                m_layout->removeWidget(m_contentWidget);
                m_contentWidget->hide();
                m_contentWidget = nullptr;
            }
            loadSplitTree(tab->splitTree);
            return;
        }
    }

    // Single pane tab - show the regular ChatWidget
    if (m_splitMode) {
        fprintf(stderr, "[SplitContainer] Exiting split mode for single-pane tab\n");
        exitSplitMode();
    }

    // Hide current widget
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
    }

    // Show new widget
    m_contentWidget = m_tabWidgets.value(tabIndex, nullptr);
    fprintf(stderr, "[SplitContainer] Widget for tab %d: %p\n", tabIndex, (void*)m_contentWidget);
    if (m_contentWidget) {
        m_layout->addWidget(m_contentWidget, 1);  // Stretch to fill available space
        m_contentWidget->show();
    }
}

void SplitContainer::enterSplitMode(const ConnectionKey& firstKey, const QString& firstChannelName)
{
    fprintf(stderr, "[SplitContainer] enterSplitMode: firstChannelName=%s\n", firstChannelName.toUtf8().constData());

    if (m_splitMode) {
        fprintf(stderr, "[SplitContainer] enterSplitMode: already in split mode, returning\n");
        return;
    }

    m_splitMode = true;
    fprintf(stderr, "[SplitContainer] m_splitMode set to true\n");

    // Hide current tab widget
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
        m_contentWidget = nullptr;
    }

    // Create initial leaf node
    QUuid leafId = m_tree.createLeaf(firstKey);
    m_tree.setRootId(leafId);

    // Build the view
    rebuildSplitView();

    // Hide header on single pane (no need for header when only one pane)
    if (m_panes.contains(leafId)) {
        m_panes[leafId]->setHeaderVisible(false);
    }

    emit splitModeChanged(true);
    emit splitLayoutChanged();
    emit splitStructureChanged();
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

void SplitContainer::exitSplitMode()
{
    fprintf(stderr, "[SplitContainer] exitSplitMode called, m_splitMode=%d\n", m_splitMode);

    if (!m_splitMode) {
        fprintf(stderr, "[SplitContainer] exitSplitMode: not in split mode, returning\n");
        return;
    }

    m_splitMode = false;
    fprintf(stderr, "[SplitContainer] m_splitMode set to false\n");

    // Clear split widgets
    clearSplitWidgets();
    m_tree.clear();

    // Restore tab view
    fprintf(stderr, "[SplitContainer] exitSplitMode: restoring tab view, m_currentTabIndex=%d\n", m_currentTabIndex);
    if (m_currentTabIndex >= 0) {
        setCurrentTab(m_currentTabIndex);
    }

    emit splitModeChanged(false);
    fprintf(stderr, "[SplitContainer] exitSplitMode complete\n");
}

void SplitContainer::loadSplitTree(const SplitTree& tree)
{
    fprintf(stderr, "[SplitContainer] loadSplitTree called, tree.isEmpty()=%d\n", tree.isEmpty());

    if (tree.isEmpty()) {
        exitSplitMode();
        return;
    }

    // Only enter split mode if there's more than one leaf (actual split)
    QList<QUuid> leaves = tree.allLeaves();
    fprintf(stderr, "[SplitContainer] loadSplitTree: leaves.size()=%lld\n", (long long)leaves.size());
    if (leaves.size() <= 1) {
        // Single leaf = not a real split, exit split mode
        exitSplitMode();
        return;
    }

    m_splitMode = true;
    fprintf(stderr, "[SplitContainer] loadSplitTree: m_splitMode set to true\n");

    // Hide current tab widget
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
        m_contentWidget = nullptr;
    }

    // Clear existing
    clearSplitWidgets();
    m_tree = tree;

    // Rebuild
    rebuildSplitView();

    // Update header visibility (reuse leaves variable from above)
    leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(leaves.size() > 1);
        }
    }

    emit splitModeChanged(true);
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
    fprintf(stderr, "[SplitContainer] rebuildSplitView: start\n");
    // Clear old widgets from layout
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        fprintf(stderr, "[SplitContainer] rebuildSplitView: removed old contentWidget\n");
    }

    clearSplitWidgets();
    fprintf(stderr, "[SplitContainer] rebuildSplitView: cleared split widgets\n");

    if (!m_tree.hasRoot()) {
        m_contentWidget = nullptr;
        fprintf(stderr, "[SplitContainer] rebuildSplitView: no root, done\n");
        return;
    }

    // Build widget tree
    fprintf(stderr, "[SplitContainer] rebuildSplitView: building widget for rootId=%s\n",
            m_tree.rootId().toString().toUtf8().constData());
    m_contentWidget = buildWidgetForNode(m_tree.rootId());
    fprintf(stderr, "[SplitContainer] rebuildSplitView: buildWidgetForNode returned %p\n", (void*)m_contentWidget);
    if (m_contentWidget) {
        m_layout->addWidget(m_contentWidget);
        m_contentWidget->show();
    }
    fprintf(stderr, "[SplitContainer] rebuildSplitView: done\n");
}

QWidget* SplitContainer::buildWidgetForNode(const QUuid& nodeId)
{
    fprintf(stderr, "[SplitContainer] buildWidgetForNode: nodeId=%s\n", nodeId.toString().toUtf8().constData());
    const SplitNodeData* data = m_tree.node(nodeId);
    if (!data) {
        fprintf(stderr, "[SplitContainer] buildWidgetForNode: no data found\n");
        return nullptr;
    }

    if (data->isLeaf()) {
        fprintf(stderr, "[SplitContainer] buildWidgetForNode: creating pane for leaf, channelId=%s\n",
                data->connectionKey.channelId.toUtf8().constData());
        // Get channel name from cache (channelId is not the display name!)
        Channel channel = ChatTabManager::instance()->getChannelForConnection(data->connectionKey);
        QString channelName = channel.displayName().isEmpty() ? channel.name() : channel.displayName();
        if (channelName.isEmpty()) {
            channelName = data->connectionKey.channelId; // Fallback
        }
        return createPane(nodeId, data->connectionKey, channelName);
    } else {
        fprintf(stderr, "[SplitContainer] buildWidgetForNode: creating node for branch, dir=%d\n",
                static_cast<int>(data->direction));
        SplitNode* node = createNode(nodeId, data->direction);

        fprintf(stderr, "[SplitContainer] buildWidgetForNode: building childA=%s\n",
                data->childA.toString().toUtf8().constData());
        QWidget* first = buildWidgetForNode(data->childA);
        fprintf(stderr, "[SplitContainer] buildWidgetForNode: building childB=%s\n",
                data->childB.toString().toUtf8().constData());
        QWidget* second = buildWidgetForNode(data->childB);

        if (first) {
            node->setFirstWidget(first);
        }
        if (second) {
            node->setSecondWidget(second);
        }

        fprintf(stderr, "[SplitContainer] buildWidgetForNode: setting splitRatio=%f\n", data->splitRatio);
        node->setSplitRatio(data->splitRatio);
        fprintf(stderr, "[SplitContainer] buildWidgetForNode: branch node done\n");

        return node;
    }
}

SplitPane* SplitContainer::createPane(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName)
{
    fprintf(stderr, "[SplitContainer] createPane: nodeId=%s channelName=%s\n",
            nodeId.toString().toUtf8().constData(), channelName.toUtf8().constData());
    SplitPane* pane = new SplitPane(nodeId, key, channelName, this);
    fprintf(stderr, "[SplitContainer] createPane: SplitPane created\n");

    connect(pane, &SplitPane::closeRequested, this, &SplitContainer::onPaneCloseRequested);
    connect(pane, &SplitPane::splitRequested, this, &SplitContainer::onPaneSplitRequested);
    connect(pane, &SplitPane::replaceRequested, this, &SplitContainer::onPaneReplaceRequested);
    connect(pane, &SplitPane::dragStarted, this, &SplitContainer::onPaneDragStarted);

    m_panes[nodeId] = pane;
    fprintf(stderr, "[SplitContainer] createPane: done\n");
    return pane;
}

SplitNode* SplitContainer::createNode(const QUuid& nodeId, SplitDirection direction)
{
    SplitNode* node = new SplitNode(nodeId, direction, this);

    connect(node, &SplitNode::splitRatioChanged, this, &SplitContainer::onSplitRatioChanged);

    m_nodes[nodeId] = node;
    return node;
}

void SplitContainer::onPaneCloseRequested(const QUuid& nodeId)
{
    fprintf(stderr, "[SplitContainer] onPaneCloseRequested: nodeId=%s\n", nodeId.toString().toUtf8().constData());

    SplitPane* pane = m_panes.value(nodeId, nullptr);
    if (!pane) {
        fprintf(stderr, "[SplitContainer] onPaneCloseRequested: pane not found\n");
        return;
    }

    ConnectionKey key = pane->connectionKey();
    QString channelName = pane->channelName();

    // Find parent
    QUuid parentId = m_tree.findParent(nodeId);

    if (parentId.isNull()) {
        // This is the root - exit split mode
        emit paneReturnedToTabBar(key, channelName);
        exitSplitMode();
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

    // Check if only one leaf remains - exit split mode
    QList<QUuid> leaves = m_tree.allLeaves();
    fprintf(stderr, "[SplitContainer] onPaneCloseRequested: remaining leaves=%d\n", leaves.size());
    if (leaves.size() <= 1) {
        // Only one pane left, exit split mode entirely
        fprintf(stderr, "[SplitContainer] onPaneCloseRequested: exiting split mode (1 or fewer leaves)\n");
        exitSplitMode();
        emit splitLayoutChanged();
        emit splitStructureChanged();
        return;
    }

    // Rebuild the view
    rebuildSplitView();

    // Update header visibility
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(leaves.size() > 1);
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction,
                                           const ConnectionKey& newKey, const QString& newChannelName,
                                           bool insertFirst)
{
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: nodeId=%s dir=%d insertFirst=%d\n",
            nodeId.toString().toUtf8().constData(), static_cast<int>(direction), insertFirst);
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: newKey channelId=%s\n",
            newKey.channelId.toUtf8().constData());

    // Create new leaf for the dropped content
    QUuid newLeafId = m_tree.createLeaf(newKey);
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: created newLeafId=%s\n",
            newLeafId.toString().toUtf8().constData());

    // Create new branch
    QUuid childA = insertFirst ? newLeafId : nodeId;
    QUuid childB = insertFirst ? nodeId : newLeafId;
    QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: created branchId=%s\n",
            branchId.toString().toUtf8().constData());

    // Replace the old node with the new branch
    m_tree.replaceNode(nodeId, branchId);
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: replaced node, calling rebuildSplitView\n");

    // Rebuild
    rebuildSplitView();
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: rebuildSplitView done\n");

    // All panes should now show headers
    for (auto* pane : m_panes) {
        pane->setHeaderVisible(true);
    }
    fprintf(stderr, "[SplitContainer] onPaneSplitRequested: done\n");

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneReplaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName)
{
    SplitPane* oldPane = m_panes.value(nodeId, nullptr);
    if (!oldPane) {
        return;
    }

    // Get old connection info to return to tab bar
    ConnectionKey oldKey = oldPane->connectionKey();
    QString oldChannelName = oldPane->channelName();

    // Update the node data
    SplitNodeData* data = m_tree.node(nodeId);
    if (data) {
        data->connectionKey = newKey;
    }

    // Emit signal to return old pane to tab bar
    emit paneReturnedToTabBar(oldKey, oldChannelName);

    // Rebuild
    rebuildSplitView();

    // Update header visibility
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(leaves.size() > 1);
        }
    }

    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::onPaneDragStarted(const QUuid& nodeId)
{
    // The pane started a drag operation
    // When dropped elsewhere, the pane will be closed via closeRequested
    // For now, we don't need to do anything special here
}

void SplitContainer::onSplitRatioChanged(const QUuid& nodeId, double ratio)
{
    fprintf(stderr, "[SplitContainer] onSplitRatioChanged: nodeId=%s ratio=%f\n",
            nodeId.toString().toUtf8().constData(), ratio);
    SplitNodeData* data = m_tree.node(nodeId);
    if (data) {
        fprintf(stderr, "[SplitContainer] onSplitRatioChanged: updating tree node, old ratio=%f\n", data->splitRatio);
        data->splitRatio = ratio;
        emit splitLayoutChanged();
    } else {
        fprintf(stderr, "[SplitContainer] onSplitRatioChanged: node not found in tree!\n");
    }
}

bool SplitContainer::extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName) const
{
    if (!mimeData->hasFormat("application/x-streamchat-channel")) {
        return false;
    }

    QByteArray data = mimeData->data("application/x-streamchat-channel");
    QDataStream stream(&data, QIODevice::ReadOnly);

    // FlowTabBar format: tabIndex << channelName << displayName << platform
    int tabIndex;
    QString name, displayName;
    int platform;
    stream >> tabIndex >> name >> displayName >> platform;

    // Get full connection info from tab manager
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(tabIndex);
    if (!tab) {
        return false;
    }

    key = tab->primaryConnectionKey();

    // Get channel name from cache (more reliable than drag data)
    Channel channel = manager->getChannelForConnection(key);
    if (!channel.displayName().isEmpty()) {
        channelName = channel.displayName();
    } else if (!channel.name().isEmpty()) {
        channelName = channel.name();
    } else {
        // Fallback to drag data
        channelName = displayName.isEmpty() ? name : displayName;
    }

    return true;
}

void SplitContainer::dragEnterEvent(QDragEnterEvent* event)
{
    if (!m_splitMode) {
        // In non-split mode, accept drops to enter split mode
        ConnectionKey key;
        QString channelName;
        if (extractDragData(event->mimeData(), key, channelName)) {
            event->acceptProposedAction();
            m_dropZone = DropZone::Center;
            update();
        }
    }
}

void SplitContainer::dragMoveEvent(QDragMoveEvent* event)
{
    if (!m_splitMode) {
        event->acceptProposedAction();
    }
}

void SplitContainer::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_dropZone = DropZone::None;
    update();
}

void SplitContainer::dropEvent(QDropEvent* event)
{
    ConnectionKey key;
    QString channelName;
    if (!extractDragData(event->mimeData(), key, channelName)) {
        return;
    }

    m_dropZone = DropZone::None;
    update();

    if (!m_splitMode) {
        // Enter split mode with the dropped content
        enterSplitMode(key, channelName);
    }

    event->acceptProposedAction();
}

void SplitContainer::handleDropFromChatWidget(QDropEvent* event, DropZone zone, int sourceTabIndex)
{
    fprintf(stderr, "[SplitContainer] handleDropFromChatWidget: sourceTabIndex=%d zone=%d m_splitMode=%d m_currentTabIndex=%d\n",
            sourceTabIndex, static_cast<int>(zone), m_splitMode, m_currentTabIndex);

    // Only handle when not in split mode (entering split mode)
    if (m_splitMode) {
        fprintf(stderr, "[SplitContainer] handleDropFromChatWidget: blocked - already in split mode\n");
        return;
    }

    // Extract dropped tab info
    ConnectionKey droppedKey;
    QString droppedChannelName;
    if (!extractDragData(event->mimeData(), droppedKey, droppedChannelName)) {
        return;
    }

    // Get current tab's connection info
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* currentTab = manager->tab(m_currentTabIndex);
    if (!currentTab) {
        return;
    }

    ConnectionKey currentKey = currentTab->primaryConnectionKey();
    Channel currentChannel = ChatTabManager::instance()->getChannelForConnection(currentKey);
    QString currentChannelName = currentChannel.displayName().isEmpty() ? currentChannel.name() : currentChannel.displayName();

    // Don't split with itself
    if (currentKey == droppedKey) {
        return;
    }

    // Enter split mode
    m_splitMode = true;

    // Hide current tab widget
    if (m_contentWidget) {
        m_layout->removeWidget(m_contentWidget);
        m_contentWidget->hide();
        m_contentWidget = nullptr;
    }

    // Determine split direction and order based on drop zone
    SplitDirection direction;
    bool droppedFirst;

    switch (zone) {
        case DropZone::Left:
            direction = SplitDirection::Horizontal;
            droppedFirst = true;
            break;
        case DropZone::Right:
            direction = SplitDirection::Horizontal;
            droppedFirst = false;
            break;
        case DropZone::Top:
            direction = SplitDirection::Vertical;
            droppedFirst = true;
            break;
        case DropZone::Bottom:
            direction = SplitDirection::Vertical;
            droppedFirst = false;
            break;
        case DropZone::Center:
        default:
            // Center drop: replace current with dropped (single pane, no split)
            direction = SplitDirection::Horizontal;
            droppedFirst = false;
            break;
    }

    // Create leaf nodes for both channels
    QUuid currentLeafId = m_tree.createLeaf(currentKey);
    QUuid droppedLeafId = m_tree.createLeaf(droppedKey);

    if (zone == DropZone::Center) {
        // Just show the dropped content (replaces current)
        m_tree.setRootId(droppedLeafId);
    } else {
        // Create branch with both
        QUuid childA = droppedFirst ? droppedLeafId : currentLeafId;
        QUuid childB = droppedFirst ? currentLeafId : droppedLeafId;
        QUuid branchId = m_tree.createBranch(direction, childA, childB, 0.5);
        m_tree.setRootId(branchId);
    }

    // Build the view
    rebuildSplitView();

    // Update header visibility - show headers when more than one pane
    QList<QUuid> leaves = m_tree.allLeaves();
    for (const QUuid& id : leaves) {
        if (m_panes.contains(id)) {
            m_panes[id]->setHeaderVisible(leaves.size() > 1);
        }
    }

    event->acceptProposedAction();
    emit splitModeChanged(true);
    emit splitLayoutChanged();
    emit splitStructureChanged();
}

void SplitContainer::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    if (m_dropZone != DropZone::None && !m_splitMode) {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        QColor highlightColor(100, 149, 237, 64);
        painter.fillRect(rect(), highlightColor);

        painter.setPen(QPen(highlightColor.darker(150), 3));
        painter.drawRect(rect().adjusted(2, 2, -2, -2));
    }
}

bool SplitContainer::eventFilter(QObject* watched, QEvent* event)
{
    // Forward drag events from children to ourselves when not in split mode
    if (!m_splitMode) {
        if (event->type() == QEvent::DragEnter) {
            QDragEnterEvent* dragEvent = static_cast<QDragEnterEvent*>(event);
            dragEnterEvent(dragEvent);
            if (dragEvent->isAccepted()) {
                return true;
            }
        } else if (event->type() == QEvent::DragMove) {
            QDragMoveEvent* dragEvent = static_cast<QDragMoveEvent*>(event);
            dragMoveEvent(dragEvent);
            if (dragEvent->isAccepted()) {
                return true;
            }
        } else if (event->type() == QEvent::DragLeave) {
            QDragLeaveEvent* dragEvent = static_cast<QDragLeaveEvent*>(event);
            dragLeaveEvent(dragEvent);
            return true;
        } else if (event->type() == QEvent::Drop) {
            QDropEvent* dropEvent = static_cast<QDropEvent*>(event);
            this->dropEvent(dropEvent);
            if (dropEvent->isAccepted()) {
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}
