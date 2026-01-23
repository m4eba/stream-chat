#ifndef CHAT_TAB_MANAGER_H
#define CHAT_TAB_MANAGER_H

#include <QObject>
#include <QHash>
#include <QList>
#include <QColor>
#include "core/models/channel.h"
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/connection_state.h"
#include "emotes/emote_cache.h"
#include "database/channel_dao.h"
#include "database/tab_dao.h"
#include "chat_connection_manager.h"
#include "ui/split/split_tree.h"

struct ChatTab {
    int dbId = 0;
    SplitTree splitTree;           // Tree of panes (single leaf for simple tab, multi-leaf for split)
    int accountId = 0;             // Default account for this tab (0 = anonymous)
    QColor accountColor;           // Color for tab indicator
    bool isHidden = false;         // Hidden tab (connection alive, not in tab bar)

    // Helper to get all connection keys in this tab
    QList<ConnectionKey> connectionKeys() const;

    // Helper to get primary connection (first leaf) for display purposes
    ConnectionKey primaryConnectionKey() const;

    // Check if tab contains a specific connection
    bool hasConnection(const ConnectionKey& key) const;

    // Access messages through connection manager (for primary connection)
    const QList<ChatMessage>& messages() const;
    const QSet<QString>& timedOutUsers() const;
};

class ChatTabManager : public QObject {
    Q_OBJECT

public:
    static ChatTabManager* instance();

    // Tab management
    int openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId = 0, const QUrl& profileImageUrl = QUrl());
    void closeTab(int index);
    void hideTab(int index);
    int showHiddenTab(const ConnectionKey& key);
    void moveTab(int from, int to);

    int tabCount() const { return m_tabs.size(); }
    const QList<ChatTab>& tabs() const { return m_tabs; }
    ChatTab* tab(int index);
    const ChatTab* tab(int index) const;

    int activeTabIndex() const { return m_activeTabIndex; }
    void setActiveTabIndex(int index);
    ChatTab* activeTab();

    bool isTabHidden(int index) const;
    QList<int> findVisibleTabsForConnection(const ConnectionKey& key) const;
    int findHiddenTabForConnection(const ConnectionKey& key) const;

    // Split operations on active/specified tab
    void addPaneToTab(int tabIndex, const ConnectionKey& key, const QString& channelName,
                      const QUuid& targetNodeId, SplitDirection direction, bool insertFirst);
    void replacePaneInTab(int tabIndex, const QUuid& nodeId, const ConnectionKey& newKey, const QString& channelName);
    void removePaneFromTab(int tabIndex, const QUuid& nodeId);
    void setSplitTree(int tabIndex, const SplitTree& tree);

    // Channel operations (operates on primary channel of tab)
    void setChannelFavorite(int index, bool favorite);
    void refreshChannelInfo(int index);

    // Get channel info for a connection key
    Channel getChannelForConnection(const ConnectionKey& key) const;

    // Message operations (routes to correct connection based on target)
    void sendMessage(int tabIndex, const ConnectionKey& key, const QString& message);
    void sendReply(int tabIndex, const ConnectionKey& key, const QString& message, const QString& replyToId);

    // Account operations
    QList<int> getTabsUsingAccount(int accountId) const;
    void setTabToAnonymous(int index);
    void updateAccountColor(int accountId, const QColor& color);

    // Emote cache access
    EmoteCache* emoteCache() { return EmoteCache::instance(); }

signals:
    void tabOpened(int index);
    void tabClosed(int index);
    void tabHidden(int index);
    void tabShown(int index);
    void tabMoved(int from, int to);
    void activeTabChanged(int index);
    void tabUpdated(int index);
    void tabSplitChanged(int index);  // Emitted when tab's split tree changes

    // Connection-specific signals (includes which connection in the tab)
    void messageReceived(int tabIndex, const ConnectionKey& key, const ChatMessage& message);
    void eventReceived(int tabIndex, const ConnectionKey& key, ChatEventPtr event);
    void connectionStateChanged(int tabIndex, const ConnectionKey& key, ConnectionState state);
    void messagesUpdated(int tabIndex, const ConnectionKey& key);
    void channelInfoUpdated(int tabIndex, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onEventReceived(const ConnectionKey& key, ChatEventPtr event);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onSelfUserUpdated(const ConnectionKey& key, const ChatUser& user);
    void onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void onChannelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId);
    void onGlobalEmotesLoaded();
    void onChannelEmotesLoaded(const QString& channelId);

private:
    explicit ChatTabManager(QObject* parent = nullptr);
    void loadOpenTabs();
    void saveTabOrder();
    void parseMessageEmotes(ChatMessage& message, const QString& channelId);
    QList<int> findTabsByConnectionKey(const ConnectionKey& key) const;

    // Subscription management
    void subscribeToAllLeaves(int tabIndex);
    void unsubscribeFromAllLeaves(int tabIndex);
    void subscribeToLeaf(int tabIndex, const ConnectionKey& key, const QString& channelName);
    void unsubscribeFromLeaf(int tabIndex, const ConnectionKey& key);

    static ChatTabManager* s_instance;
    QList<ChatTab> m_tabs;
    int m_activeTabIndex = -1;

    // Hidden tabs (connection alive, not in tab bar)
    struct HiddenTabEntry {
        ChatTab tab;
        int subscriberId;  // Index it had when hidden (for unsubscribe cleanup)
        QSet<ConnectionKey> subscriptionKeys;
    };
    QList<HiddenTabEntry> m_hiddenTabs;

    // Track which tabs are subscribed to which connections (for cleanup)
    QHash<int, QSet<ConnectionKey>> m_tabSubscriptions;

    ChannelDao* m_channelDao;
    TabDao* m_tabDao;

    // Cache channel info for connections
    QHash<ConnectionKey, Channel> m_channelCache;
};

#endif // CHAT_TAB_MANAGER_H
