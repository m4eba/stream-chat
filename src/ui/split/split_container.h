#ifndef SPLIT_CONTAINER_H
#define SPLIT_CONTAINER_H

#include <QWidget>
#include <QVBoxLayout>
#include <QHash>
#include "split_tree.h"
#include "split_pane.h"
#include "split_node.h"
#include "ui/full_screen.h"

class DropHighlight;

/**
 * SplitContainer manages the split view system.
 *
 * Every tab is displayed via its split tree (even single-channel tabs use a
 * single-leaf tree).
 */
class SplitContainer : public QWidget, public FullScreenContent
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

    // Titles of all current panes
    QStringList paneTitles() const;

    // Empty state widget (shown when no tab is selected)
    void setEmptyStateWidget(QWidget* widget);

    // Remove pane by node ID (used when specific pane is dragged to tab bar)
    void removePaneByNodeId(const QUuid& nodeId);

    // Splits the pane that has this widget in it, which keeps running
    void openBeside(const QWidget* widget, const ViewKey& view, const QString& channelName);

    // The headers cover their panes in full screen
    void setFullScreen(bool isFullScreen) override;
    void showControlsAt(const QPoint& globalPos) override;
    void hideControls() override;
    bool keepsControlsAt(const QPoint& globalPos) const override;

signals:
    // Emitted when split layout changes (for persistence)
    void splitLayoutChanged();
    // Emitted when panes are added or removed, or one shows something else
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
    void onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction, const DraggedView& dragged,
                              bool insertFirst);
    void onPaneReplaceRequested(const QUuid& nodeId, const DraggedView& dragged);
    void onPaneViewChanged(const QUuid& nodeId, const ViewKey& view);
    void onTabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst);
    void onPaneDragCompletedWithMove(const QUuid& nodeId);
    void onPaneDroppedOutside(const QUuid& nodeId, const QPoint& globalPos);
    void onSplitRatioChanged(const QUuid& nodeId, double ratio);

private:
    QWidget* buildWidgetForNode(const QUuid& nodeId);
    // Keeps the panes that still show the same, so that their players go on
    void rebuildSplitView();
    SplitPane* createPane(const QUuid& nodeId, const ViewKey& view);
    // Dropping along the outer edge of a tab with several panes puts the pane
    // next to all of them, over the full width or height
    void watchDrops(QWidget* pane);
    DropZone edgeZoneAt(const QPoint& pos) const;
    bool dropOnEdge(const DraggedView& dragged, DropZone zone);
    SplitNode* createNode(const QUuid& nodeId, SplitDirection direction);

    // Layout
    QVBoxLayout* m_layout;
    QWidget* m_contentWidget = nullptr;
    QWidget* m_emptyState = nullptr;
    DropHighlight* m_edgeHighlight;
    int m_currentTabId = -1;
    bool m_isFullScreen = false;

    // Split tree (always active, even for single-leaf tabs)
    SplitTree m_tree;
    QHash<QUuid, SplitPane*> m_panes;
    QHash<QUuid, SplitNode*> m_nodes;
};

#endif // SPLIT_CONTAINER_H
