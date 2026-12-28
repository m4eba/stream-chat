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
#include "view_types.h"

struct ChatTab {
    int dbId = 0;
    SplitTree splitTree;           // Tree of panes (single leaf for simple tab, multi-leaf for split)
    bool isHidden = false;         // Hidden tab (connection alive, not in tab bar)
    QString customName;            // User-set custom tab name (empty = auto-name from channels)

    ViewSessions sessions;         // Keeps the state of its views while other tabs are shown

    // Stands for the tab where only one view fits
    ViewKey mainView() const { return splitTree.mainView(); }

    // Live chats it shows, which are the only views with a connection
    QSet<ConnectionKey> chats() const;

    // Whether one of its views is of the live channel, so that the sidebar can bring it back
    bool follows(const ConnectionKey& channel) const;

    // Hidden tabs come back through the sidebar, so one of its views has to be listed there
    bool canHide() const;
};

class ChatTabManager : public QObject {
    Q_OBJECT

public:
    static ChatTabManager* instance();

    // Tab management - all identifiers are dbId (stable database ID)
    // Always opens another tab. openView() goes to the one that shows the view already
    int openTab(const ViewKey& view, const QString& channelName, const QUrl& profileImageUrl = QUrl());
    int openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId = 0, const QUrl& profileImageUrl = QUrl());
    // Switches to the tab with this view, and on to the next one if several have it. Shows a
    // hidden tab again, and opens a new one otherwise
    int openView(const ViewKey& view, const QString& channelName = QString(), const QUrl& profileImageUrl = QUrl());
    void closeTab(int dbId);
    void hideTab(int dbId);
    int showHiddenTab(const ViewKey& view);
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

    QList<int> findVisibleTabs(const ViewKey& view) const;

    // Split operations on specified tab (by dbId)
    void addPaneToTab(int dbId, const ViewKey& view, const QString& channelName,
                      const QUuid& targetNodeId, SplitDirection direction, bool insertFirst);
    void replacePaneInTab(int dbId, const QUuid& nodeId, const ViewKey& view, const QString& channelName);
    void removePaneFromTab(int dbId, const QUuid& nodeId);
    void setSplitTree(int dbId, const SplitTree& tree);

    // Tab naming
    void setTabCustomName(int dbId, const QString& name);
    QStringList tabTitles(int dbId) const;  // One for each pane

    // Channel operations (operates on primary channel of tab)
    void setChannelFavorite(int dbId, bool favorite);
    void refreshChannelInfo(int dbId);

    // Get channel info for a connection key
    Channel getChannelForConnection(const ConnectionKey& key) const;
    QString channelName(const ConnectionKey& key) const;
    // Check if a channel is currently live (reads from database)
    bool isChannelLive(const ConnectionKey& key) const;
    // Remember the name of a channel, unless it's known already (used when creating splits from drags).
    // Saved views of channels that aren't in the sidebar only have the ID instead of the name
    void cacheChannel(const ConnectionKey& key, const QString& channelName);

    // Message operations
    void sendMessage(const ConnectionKey& key, const QString& message);
    void sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId);

    // Account operations
    QList<int> getTabsUsingAccount(int accountId) const;
    // Switches the panes that use the account to anonymous
    void setAccountToAnonymous(int dbId, int accountId);

    // Emote cache access
    EmoteCache* emoteCache() { return EmoteCache::instance(); }
    // What the emotes of the channel are stored under
    QString emoteChannelId(const ConnectionKey& key) const;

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
    void echoOwnMessage(const ConnectionKey& key, const QString& message, const QString& replyToId = {});
    void reparseMessages(const ConnectionKey& key);  // And show them again

    int findHiddenTab(const ViewKey& view) const;
    void activateLastTab();
    void loadEmotes(const ConnectionKey& key);

    // Connects and disconnects chats, so that the tab keeps the ones it shows, even while hidden
    void updateChats(int dbId, const QSet<ConnectionKey>& previous, const QSet<ConnectionKey>& current);
    // Tells the sidebar which accounts have these channels open or hidden
    void updateSidebar(const QList<ViewKey>& views);

    static ChatTabManager* s_instance;

    // All tabs keyed by stable dbId (includes hidden tabs)
    QHash<int, ChatTab> m_tabs;
    // Display order of visible tabs (list of dbIds)
    QList<int> m_tabOrder;
    int m_activeTabId = -1;

    ChannelDao* m_channelDao;
    TabDao* m_tabDao;

    // Cache channel info for connections
    QHash<ConnectionKey, Channel> m_channelCache;
};

#endif // CHAT_TAB_MANAGER_H
