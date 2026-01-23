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
 * It can display content in two modes:
 * 1. Single mode: Shows a single ChatWidget for the selected tab (no splits)
 * 2. Split mode: Shows multiple panes in a recursive split layout
 *
 * When tabs are dragged onto panes, splits are created and the tab
 * is removed from the tab bar. Headers are shown on panes when split.
 */
class SplitContainer : public QWidget
{
    Q_OBJECT

public:
    explicit SplitContainer(QWidget* parent = nullptr);

    // Mode management
    bool isSplitMode() const { return m_splitMode; }
    void enterSplitMode(const ConnectionKey& firstKey, const QString& firstChannelName);
    void exitSplitMode();

    // For non-split mode: set which tab to display
    void setCurrentTab(int tabIndex);
    int currentTabIndex() const { return m_currentTabIndex; }

    // Access the chat widget for a tab (only valid in non-split mode)
    void setChatWidget(int tabIndex, QWidget* widget);
    QWidget* chatWidget(int tabIndex) const;
    void removeChatWidget(int tabIndex);
    void moveChatWidget(int from, int to);

    // Split tree access
    const SplitTree& splitTree() const { return m_tree; }
    void loadSplitTree(const SplitTree& tree);

    // Get channel names of all current panes
    QStringList paneChannelNames() const;

signals:
    // Emitted when a tab is consumed by a split (should be removed from tab bar)
    void tabConsumedBySplit(int tabIndex, const ConnectionKey& key);
    // Emitted when a pane is closed and should return to tab bar
    void paneReturnedToTabBar(const ConnectionKey& key, const QString& channelName);
    // Emitted when split mode changes
    void splitModeChanged(bool splitMode);
    // Emitted when split layout changes (for persistence)
    void splitLayoutChanged();
    // Emitted when panes are added or removed (structural change)
    void splitStructureChanged();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onPaneCloseRequested(const QUuid& nodeId);
    void onPaneSplitRequested(const QUuid& nodeId, SplitDirection direction,
                               const ConnectionKey& newKey, const QString& newChannelName, bool insertFirst);
    void onPaneReplaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName);
    void onPaneDragStarted(const QUuid& nodeId);
    void onSplitRatioChanged(const QUuid& nodeId, double ratio);

private:
    QWidget* buildWidgetForNode(const QUuid& nodeId);
    void rebuildSplitView();
    void clearSplitWidgets();
    SplitPane* createPane(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName);
    SplitNode* createNode(const QUuid& nodeId, SplitDirection direction);

    bool extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName) const;
    void handleDropFromChatWidget(QDropEvent* event, DropZone zone, int sourceTabIndex);

    // Layout
    QVBoxLayout* m_layout;
    QWidget* m_contentWidget = nullptr;

    // Non-split mode
    QHash<int, QWidget*> m_tabWidgets;
    int m_currentTabIndex = -1;

    // Split mode
    bool m_splitMode = false;
    SplitTree m_tree;
    QHash<QUuid, SplitPane*> m_panes;
    QHash<QUuid, SplitNode*> m_nodes;

    // Drop indicator for initial drop
    DropZone m_dropZone = DropZone::None;
};

#endif // SPLIT_CONTAINER_H
