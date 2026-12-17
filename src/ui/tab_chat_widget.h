#ifndef TAB_CHAT_WIDGET_H
#define TAB_CHAT_WIDGET_H

#include <QWidget>
#include <QVBoxLayout>
#include <QUuid>
#include "flow_tab_bar.h"
#include "split/split_container.h"
#include "core/models/channel.h"
#include "core/models/connection_state.h"
#include "services/chat_connection_manager.h"

class QLabel;
class MentionDetector;

/**
 * TabChatWidget contains a FlowTabBar + SplitContainer.
 * It's a reusable component for both MainWindow and ChatWindow.
 *
 * The parent window is responsible for:
 * - Adding/removing tabs via addTab()/removeTab()
 * - Responding to signals (tabCloseRequested, currentTabChanged, etc.)
 * - Persisting tab state
 *
 * This widget handles:
 * - Rendering the tab bar and split container
 * - User interaction with tabs (click, drag, close)
 * - Split pane management within the current tab
 */
class TabChatWidget : public QWidget {
    Q_OBJECT

public:
    explicit TabChatWidget(const QString& widgetId, bool showSidebarButtons = false, QWidget* parent = nullptr);
    ~TabChatWidget();

    QString widgetId() const { return m_widgetId; }

    // Tab management (called by parent window)
    void addTab(int tabId, const Channel& channel);
    void removeTab(int tabId);
    void updateTab(int tabId, const Channel& channel);
    void setTabSplitTree(int tabId, const SplitTree& tree);
    void setTabName(int tabId, const QString& name);
    void setAutoTabName(int tabId, const QStringList& channelNames, int maxLength);
    void setTabFavorite(int tabId, bool favorite);
    void updateConnectionState(int tabId, ConnectionState state);
    void moveTab(int tabId, int newPosition);
    int tabCount() const;

    // Current tab
    void setCurrentTab(int tabId);
    int currentTabId() const;

    // Split container access
    SplitContainer* splitContainer() const { return m_splitContainer; }
    FlowTabBar* tabBar() const { return m_tabBar; }
    QStringList paneChannelNames() const;

    // State persistence helpers
    QByteArray saveSplitState() const;
    void restoreSplitState(const QByteArray& state);

signals:
    // User interactions (parent window should handle these)
    void tabCloseRequested(int tabId);
    void tabHideRequested(int tabId);
    void currentTabChanged(int tabId);
    void tabMoved(int fromIndex, int toIndex);
    void tabRenameRequested(int tabId);
    void favoriteToggled(int tabId, bool favorite);
    void openInPlayerRequested(int tabId);

    // Drag-drop signals
    void tabCreatedFromDrop(const ConnectionKey& key, const QString& channelName, int position, const QUuid& sourceNodeId);
    void tabDroppedFromOtherWindow(int sourceDbId, const ConnectionKey& key, const QString& channelName,
                                   int position, bool isCopy);
    void tabDroppedOutside(int sourceDbId, const ConnectionKey& key, const QString& channelName, const QPoint& globalPos);
    void tabDragCompletedWithMove(int tabId);

    // Split container events
    void splitLayoutChanged();
    void splitStructureChanged();
    void lastPaneClosed(int tabId);
    void paneReturnedToTabBar(const ConnectionKey& key, const QString& channelName);

private slots:
    void onCurrentChanged(int tabId);

private:
    void setupUi();
    void setupConnections();
    void updateAccountColors(int tabId);
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);

    QString m_widgetId;
    bool m_showSidebarButtons;

    FlowTabBar* m_tabBar;
    SplitContainer* m_splitContainer;
    QWidget* m_emptyState;
    MentionDetector* m_mentions;
    QHash<int, SplitTree> m_trees;
    QVBoxLayout* m_layout;
};

#endif // TAB_CHAT_WIDGET_H
