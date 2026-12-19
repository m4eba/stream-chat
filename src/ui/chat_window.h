#ifndef CHAT_WINDOW_H
#define CHAT_WINDOW_H

#include <QMainWindow>
#include <QUuid>
#include <QHash>
#include "tab_chat_widget.h"
#include "split/split_tree.h"
#include "core/models/connection_state.h"
#include "core/models/message_query.h"
#include "services/chat_connection_manager.h"

class ChatTabManager;

/**
 * ChatWindow is a secondary window without a sidebar.
 * It has its own independent tab list (not synced with MainWindow).
 *
 * Tabs are added via:
 * - Drag from MainWindow's sidebar
 * - Drag from another window's tab bar
 *
 * The window saves its state (geometry, tabs) when the app quits.
 * Closing the window explicitly (X button) destroys it without saving.
 */
class ChatWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit ChatWindow(const QString& windowId = QString(), QWidget* parent = nullptr);
    ~ChatWindow();

    QString windowId() const { return m_windowId; }
    TabChatWidget* tabChatWidget() const { return m_tabChatWidget; }

    // Open a channel in this window
    void openChannel(const ConnectionKey& key, const QString& channelName);

    // Show the tab with this search or filter, or open one
    void openQuery(const MessageQuery& query);

    // Switch to a tab that shows this chat. Returns false if there is none.
    bool activateTabWith(const ConnectionKey& key);

    // State persistence
    void saveState();
    void restoreState();

    // Check if this window should be saved on app quit
    bool shouldSaveOnQuit() const { return m_shouldSaveOnQuit; }

signals:
    void windowClosed(const QString& windowId);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onTabCloseRequested(int tabId);
    void onCurrentTabChanged(int tabId);
    void onTabCreatedFromDrop(const ConnectionKey& key, const QString& channelName, int position, const QUuid& sourceNodeId);
    void onTabDroppedFromOtherWindow(int sourceDbId, const ConnectionKey& key, const QString& channelName, int position, bool isCopy);
    void onLastPaneClosed(int tabId);
    void onSplitTreeChanged();

    // Connection signals
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);

private:
    void addTab(const ConnectionKey& key, const QString& channelName, int dbTabId);  // -1 if not from a main window tab
    void setupUi();
    void setupConnections();
    void loadWindowGeometry();
    void saveWindowGeometry();

    // Generate unique subscriber ID for this window's tabs
    int subscriberIdForTab(int tabIndex) const;

    QString m_windowId;
    TabChatWidget* m_tabChatWidget;

    // Local tab tracking (independent from ChatTabManager)
    struct LocalTab {
        int id;  // Local tab ID (not database ID)
        int dbTabId = -1;  // Database tab ID from ChatTabManager (for split tree lookup)
        ConnectionKey key;
        QString channelName;
        bool isLive = false;
        int viewerCount = 0;
    };
    QList<LocalTab> m_tabs;
    // Far above database IDs: drops and menus look tabs up in ChatTabManager by ID
    int m_nextTabId = 1000000000;
    int m_activeTabId = -1;

    // Whether to save state on app quit (false if explicitly closed)
    bool m_shouldSaveOnQuit = true;

    // Split trees for each local tab (ChatWindow manages its own trees)
    QHash<int, SplitTree> m_splitTrees;
};

#endif // CHAT_WINDOW_H
