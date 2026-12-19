#ifndef CHAT_TAB_MANAGER_H
#define CHAT_TAB_MANAGER_H

#include <QObject>
#include <QHash>
#include <QList>
#include <QColor>
#include "core/models/channel.h"
#include "core/models/channel_key.h"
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
    bool isHidden = false;         // Hidden tab (connection alive, not in tab bar)
    QString customName;            // User-set custom tab name (empty = auto-name from channels)

    // Helper to get all connection keys in this tab
    QList<ConnectionKey> connectionKeys() const;

    // Helper to get primary connection (first leaf) for display purposes
    ConnectionKey primaryConnectionKey() const;

    // Check if tab contains a specific connection
    bool hasConnection(const ConnectionKey& key) const;
    bool showsChat(const ConnectionKey& key) const;  // And not only its video

    // Also with another account, or its VODs
    bool showsChannel(const ChannelKey& channel) const;

    // Access messages through connection manager (for primary connection)
    const QList<ChatMessage>& messages() const;
    const QSet<QString>& timedOutUsers() const;
};

class ChatTabManager : public QObject {
    Q_OBJECT

public:
    static ChatTabManager* instance();

    // Tab management - all identifiers are dbId (stable database ID)
    int openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId = 0, const QUrl& profileImageUrl = QUrl());
    int openTab(const ConnectionKey& key, const QString& channelName, const QUrl& profileImageUrl = QUrl());
    void closeTab(int dbId);
    void hideTab(int dbId);
    int showHiddenTab(const ConnectionKey& key);
    void moveTab(int dbId, int newPosition);

    int tabCount() const { return m_tabOrder.size(); }
    ChatTab* tab(int dbId);
    const ChatTab* tab(int dbId) const;

    // Display order access
    const QList<int>& tabOrder() const { return m_tabOrder; }
    int tabIdAtPosition(int position) const;
    int tabPositionById(int dbId) const;

    int activeTabId() const { return m_activeTabId; }
    void setActiveTab(int dbId);
    ChatTab* activeTab();

    QList<int> findVisibleTabsForConnection(const ConnectionKey& key) const;
    int findHiddenTabForConnection(const ConnectionKey& key) const;
    QList<int> findTabsOfChannel(const ChannelKey& channel) const;  // By their first pane, also hidden ones

    // Split operations on specified tab (by dbId)
    void addPaneToTab(int dbId, const ConnectionKey& key, const QString& channelName,
                      const QUuid& targetNodeId, SplitDirection direction, bool insertFirst);
    void replacePaneInTab(int dbId, const QUuid& nodeId, const ConnectionKey& newKey, const QString& channelName);
    void removePaneFromTab(int dbId, const QUuid& nodeId);
    void setSplitTree(int dbId, const SplitTree& tree);

    // Tab naming
    void setTabCustomName(int dbId, const QString& name);
    QStringList getTabChannelNames(int dbId) const;

    // Channel operations (operates on primary channel of tab)
    void setChannelFavorite(int dbId, bool favorite);
    void refreshChannelInfo(int dbId);

    // Get channel info for a connection key
    Channel getChannelForConnection(const ConnectionKey& key) const;
    // Check if a channel is currently live (reads from database)
    bool isChannelLive(const ConnectionKey& key) const;
    // Cache channel info for a connection (used when creating splits from drags)
    void cacheChannelForConnection(const ConnectionKey& key, const QString& channelName);

    // Message operations (routes to correct connection based on target)
    void sendMessage(int dbId, const ConnectionKey& key, const QString& message);
    void sendMessage(const ConnectionKey& key, const QString& message);
    void sendReply(int dbId, const ConnectionKey& key, const QString& message, const QString& replyToId);
    void sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId);

    // Account operations
    QList<int> getTabsUsingAccount(int accountId) const;
    // Switches the panes that use the account to anonymous
    void setAccountToAnonymous(int dbId, int accountId);

    // Tab lookup
    QList<int> findTabsByConnectionKey(const ConnectionKey& key) const;

    // Splits the message into text, emotes, links and names
    static void parseMessageEmotes(ChatMessage& message, const ConnectionKey& key);

    // Emote cache access
    EmoteCache* emoteCache() { return EmoteCache::instance(); }

signals:
    void tabOpened(int dbId);
    void tabClosed(int dbId);
    void tabHidden(int dbId);
    void tabShown(int dbId);
    void tabMoved(int dbId);
    void activeTabChanged(int dbId);
    void tabUpdated(int dbId);
    void tabSplitChanged(int dbId);  // Emitted when tab's split tree changes

    // Connection-specific signals (emitted once per unique ConnectionKey)
    void messageReceived(const ConnectionKey& key, const ChatMessage& message);
    void eventReceived(const ConnectionKey& key, ChatEventPtr event);
    void connectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void messagesUpdated(const ConnectionKey& key);
    void channelInfoUpdated(int dbId, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onEventReceived(const ConnectionKey& key, ChatEventPtr event);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onSelfUserUpdated(const ConnectionKey& key, const ChatUser& user);
    void onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void onChannelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId);
    void onHistoryRestored(const ConnectionKey& key);
    void onGlobalEmotesLoaded();
    void onChannelEmotesLoaded(const QString& channelId);

private:
    explicit ChatTabManager(QObject* parent = nullptr);
    void loadOpenTabs();
    void saveTabOrder();
    void reparseMessages(const ConnectionKey& key);  // And show them again

    // Subscription management (all use dbId)
    void subscribeTab(int dbId);
    void unsubscribeTab(int dbId);
    void subscribeToLeaf(int dbId, const ConnectionKey& key, const QString& channelName);
    void unsubscribeFromLeaf(int dbId, const ConnectionKey& key);
    // Tells the sidebar which of these accounts still have a chat in a visible tab
    void updateOpenAccounts(const QSet<ConnectionKey>& keys);

    static ChatTabManager* s_instance;

    // All tabs keyed by stable dbId (includes hidden tabs)
    QHash<int, ChatTab> m_tabs;
    // Display order of visible tabs (list of dbIds)
    QList<int> m_tabOrder;
    int m_activeTabId = -1;

    // Track which tabs are subscribed to which connections (keyed by dbId)
    QHash<int, QSet<ConnectionKey>> m_tabSubscriptions;

    ChannelDao* m_channelDao;
    TabDao* m_tabDao;

    // Cache channel info for connections
    QHash<ConnectionKey, Channel> m_channelCache;
};

#endif // CHAT_TAB_MANAGER_H
