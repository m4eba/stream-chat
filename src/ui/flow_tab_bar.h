#ifndef FLOW_TAB_BAR_H
#define FLOW_TAB_BAR_H

#include <QWidget>
#include <QList>
#include <QHash>
#include <QColor>
#include <QPushButton>
#include <QLabel>
#include <QUuid>
#include "flow_layout.h"
#include "core/models/channel.h"
#include "core/models/connection_state.h"
#include "channel_live_indicator.h"
#include "tab_underline.h"
#include "services/chat_connection_manager.h"

class DraggableTabWidget;

// What happened in a tab since it was last open
enum class TabActivity { None, Messages, Mention };

class FlowTabBar : public QWidget {
    Q_OBJECT

public:
    explicit FlowTabBar(QWidget* parent = nullptr);

    void addTab(int dbId, const Channel& channel);
    void removeTab(int dbId);
    void updateTab(int dbId, const Channel& channel);
    void updateConnectionState(int dbId, ConnectionState state);
    void setTabFavorite(int dbId, bool favorite);
    // One color per chat, in the order of the names; invalid for a chat without an account
    void setTabAccountColors(int dbId, const QList<QColor>& colors);
    // Keeps the more important activity; opening the tab clears it
    void addTabActivity(int dbId, TabActivity activity);
    TabActivity tabActivity(int dbId) const { return m_tabs.value(dbId).activity; }
    QList<TabUnderline::Segment> tabUnderline(int dbId) const;
    void setTabName(int dbId, const QString& name);
    void setAutoTabName(int dbId, const QStringList& channelNames, int maxLength = 25);
    QString tabName(int dbId) const;

    int currentTabId() const { return m_currentTabId; }
    void setCurrentTab(int dbId);
    int count() const { return m_tabOrder.size(); }

    // Sidebar collapsed buttons (embedded in tab bar, like Chatterino)
    void setCollapsedButtonsVisible(bool visible);

    int dbIdOfWidget(QWidget* widget) const;
    void moveTab(int dbId, int newPosition);
    void setHoveredTab(int dbId);
    void setDragging(bool dragging);
    Channel channelForTab(int dbId) const;

    // ConnectionKey for cross-window drag/drop
    void setTabConnectionKey(int dbId, const ConnectionKey& key);
    void setTabChannels(int dbId, const QList<ChannelKey>& channels);
    ConnectionKey connectionKeyForTab(int dbId) const;

    // Get all tab IDs
    QList<int> tabIds() const { return m_tabOrder; }

signals:
    void currentChanged(int dbId);
    void tabCloseRequested(int dbId);
    void tabHideRequested(int dbId);
    void tabRenameRequested(int dbId);
    void favoriteToggled(int dbId, bool favorite);
    void tabMoved(int dbId, int newPosition);
    void openInPlayerRequested(int dbId);
    // Emitted when a pane is dropped to create a new tab
    // sourceNodeId is null for sidebar drags, valid UUID for pane drags
    void tabCreatedFromPane(const ConnectionKey& key, const QString& channelName, int position,
                            const QUuid& sourceNodeId = QUuid());
    // Emitted when a tab from another window is dropped here
    // sourceDbId is the original tab's dbId, isCopy=true means Shift was held (keep source)
    void tabDroppedFromOtherWindow(int sourceDbId, const ConnectionKey& key, const QString& channelName,
                                   int position, bool isCopy);
    // Emitted when a tab is dropped outside all windows (create new ChatWindow)
    void tabDroppedOutside(int dbId, const QPoint& globalPos);
    // Emitted when a tab drag completed with move action (remove source tab)
    void tabDragCompletedWithMove(int dbId);
    void expandSidebarClicked();
    void settingsClicked();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateTabStyle(int dbId);
    QString getTabText(int dbId) const;
    int dropPositionAtPoint(const QPoint& pos) const;

    struct TabData {
        DraggableTabWidget* container = nullptr;
        TabUnderline* underline = nullptr;
        ChannelLiveIndicator* liveIndicator = nullptr;
        QLabel* queryIcon = nullptr;  // Instead of the live indicator on search and filter tabs
        QPushButton* button = nullptr;
        QPushButton* playerButton = nullptr;
        QPushButton* closeButton = nullptr;
        Channel channel;
        ConnectionKey connectionKey;  // For cross-window drag/drop
        ConnectionState connectionState = ConnectionState::Disconnected;
        bool isFavorite = false;
        QList<QColor> accountColors;
        TabActivity activity = TabActivity::None;
        QString customName;    // If set, overrides channel displayName
        QStringList autoNames; // Split channels the name was generated from, if it was
    };

    void updateUnderline(const TabData& tab, bool isSelected);

    FlowLayout* m_layout;
    QHash<int, TabData> m_tabs;   // keyed by dbId
    QList<int> m_tabOrder;        // display order (dbIds)
    int m_currentTabId = -1;
    int m_hoveredTabId = -1;
    int m_dropIndicatorIndex = -1;
    bool m_isDragging = false;

    // Sidebar collapsed buttons
    QPushButton* m_expandButton = nullptr;
    QPushButton* m_settingsButton = nullptr;
};

// Draggable container widget for tabs
class DraggableTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit DraggableTabWidget(FlowTabBar* tabBar, int dbId, QWidget* parent = nullptr);
    int dbId() const { return m_dbId; }

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    FlowTabBar* m_tabBar;
    int m_dbId;
    QPoint m_dragStartPos;
    bool m_dragging = false;
};

#endif // FLOW_TAB_BAR_H
