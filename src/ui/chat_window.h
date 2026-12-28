#ifndef CHAT_WINDOW_H
#define CHAT_WINDOW_H

#include <QMainWindow>
#include <QUuid>
#include <QHash>
#include "tab_chat_widget.h"
#include "split/split_tree.h"
#include "core/models/connection_state.h"
#include "services/chat_connection_manager.h"
#include "services/view_types.h"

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

    // Open a view in this window. One without a channel only once, like a search
    void openView(const ViewKey& view, const QString& channelName);

    // Open only this view, even if a tab of the main window shows it next to others
    void openPane(const ViewKey& view, const QString& channelName);

    // Open a dragged tab of the main window with all its panes, or else only the view
    void openDropped(int sourceDbId, const ViewKey& view, const QString& channelName);

    // Switch to a tab that shows this view. Returns false if there is none.
    bool activateTabWith(const ViewKey& view);

    bool hasView(const ViewKey& view) const;

    // Takes the view out of a tab that isn't the current one, and closes the tab if that was all
    void removeFromOtherTab(const ViewKey& view);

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
    void onTabCreatedFromDrop(const ViewKey& view, const QString& channelName, int position, const QUuid& sourceNodeId);
    void onTabDroppedFromOtherWindow(int sourceDbId, const ViewKey& view, const QString& channelName, int position, bool isCopy);
    void onLastPaneClosed(int tabId);

    // Connection signals
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onChannelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId);

private:
    void setupUi();
    void setupConnections();
    void loadWindowGeometry();
    void saveWindowGeometry();

    void addTab(const ViewKey& view, const QString& channelName, int dbTabId, const SplitTree& tree);
    void onSplitTreeChanged();
    void changeTree(int tabId, const SplitTree& tree);
    // Updates the name, the sessions and the tab bar after the split tree changed
    void refreshTab(int tabId);
    void loadTree(int tabId);
    // Changes what the tab stands for, and the chat it keeps connected while other tabs are shown
    void setMainView(int tabIndex, const ViewKey& view);

    // Generate unique subscriber ID for this window's tabs
    int subscriberIdForTab(int tabIndex) const;

    QString m_windowId;
    TabChatWidget* m_tabChatWidget;

    // Local tab tracking (independent from ChatTabManager)
    struct LocalTab {
        int id;  // Local tab ID (not database ID)
        int dbTabId = -1;  // Database tab ID from ChatTabManager (for split tree lookup)
        ViewKey view;
        QString channelName;
        bool isLive = false;
        int viewerCount = 0;
        ViewSessions sessions;
        QHash<ConnectionKey, std::shared_ptr<void>> emotes;  // Keeps those of its chats loaded
    };
    static void updateEmotes(LocalTab& tab, const QList<ViewKey>& views);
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
