#ifndef SPLIT_CONTAINER_H
#define SPLIT_CONTAINER_H

#include <QWidget>
#include <QVBoxLayout>
#include <QHash>
#include "split_tree.h"
#include "split_pane.h"
#include "split_node.h"
#include "services/chat_connection_manager.h"

class FlowTabBar;

/**
 * SplitContainer manages the split view system.
 *
 * Every tab is displayed via its split tree (even single-channel tabs use a
 * single-leaf tree).
 */
class SplitContainer : public QWidget
{
    Q_OBJECT

public:
    explicit SplitContainer(QWidget* parent = nullptr);

    // Set which tab to display (loads the tab's split tree and rebuilds)
    void setCurrentTab(int dbId);
    int currentTabId() const { return m_currentTabId; }

    // Whether the current tree has multiple leaves (i.e. a split view)
    bool isSplitMode() const;

    // Split tree access
    const SplitTree& splitTree() const { return m_tree; }
    void loadSplitTree(const SplitTree& tree);

    // Get channel names of all current panes
    QStringList paneChannelNames() const;

    // Empty state widget (shown when no tab is selected)
    void setEmptyStateWidget(QWidget* widget);

    // Remove pane by node ID (used when specific pane is dragged to tab bar)
    void removePaneByNodeId(const QUuid& nodeId);

    // Update live status on panes matching the given connection key

signals:
    // Emitted when a pane is closed and should return to tab bar
    void paneReturnedToTabBar(const ConnectionKey& key, const QString& channelName);
    // Emitted when split layout changes (for persistence)
    void splitLayoutChanged();
    // Emitted when panes are added or removed (structural change)
    void splitStructureChanged();
    // Emitted when the last pane in a tab is closed
    void lastPaneClosed(int dbId);
    // Emitted when a tab was merged into this one (source tab should be closed)
    void tabConsumed(int sourceDbId);
    // Emitted when play button is clicked on a pane header
    void openInPlayerRequested(const ConnectionKey& key, const QString& channelName);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onPaneCloseRequested(const QUuid& nodeId);
    void onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction,
                               const ConnectionKey& newKey, const QString& newChannelName,
                               bool insertFirst, const QUuid& sourceNodeId,
                               PaneContentType contentType = PaneContentType::Chat);
    void onPaneReplaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName,
                                 const QUuid& sourceNodeId, PaneContentType contentType = PaneContentType::Chat);
    void onTabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst);
    void onPaneDragStarted(const QUuid& nodeId);
    void onPaneDragCompletedWithMove(const QUuid& nodeId);
    void onSplitRatioChanged(const QUuid& nodeId, double ratio);
    void onPaneQueryChanged(const QUuid& nodeId, const ConnectionKey& newKey);

private:
    QWidget* buildWidgetForNode(const QUuid& nodeId);
    void rebuildSplitView();
    void clearSplitWidgets();
    SplitPane* createPane(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName,
                          PaneContentType contentType = PaneContentType::Chat);
    // Dropping along the outer edge of a tab with several panes puts the pane
    // next to all of them, over the full width or height
    void watchDrops(QWidget* pane);
    DropZone edgeZoneAt(const QPoint& pos) const;
    void setEdgeZone(DropZone zone);
    bool dropOnEdge(const QMimeData* mimeData, DropZone zone);
    SplitNode* createNode(const QUuid& nodeId, SplitDirection direction);

    // Layout
    QVBoxLayout* m_layout;
    QWidget* m_contentWidget = nullptr;
    QWidget* m_emptyState = nullptr;
    QWidget* m_edgeHighlight = nullptr;
    DropZone m_edgeZone = DropZone::None;
    int m_currentTabId = -1;

    // Split tree (always active, even for single-leaf tabs)
    SplitTree m_tree;
    QHash<QUuid, SplitPane*> m_panes;
    QHash<QUuid, SplitNode*> m_nodes;
};

#endif // SPLIT_CONTAINER_H
