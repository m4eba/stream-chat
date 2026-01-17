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
#include "chat_connection_manager.h"

struct ChatTab {
    int dbId = 0;
    Channel channel;
    ConnectionKey connectionKey;  // Key to shared connection
    ConnectionState connectionState = ConnectionState::Disconnected;
    int accountId = 0;         // 0 = anonymous
    QColor accountColor;       // Color for tab indicator

    // Access messages through connection manager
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
    void moveTab(int from, int to);

    int tabCount() const { return m_tabs.size(); }
    const QList<ChatTab>& tabs() const { return m_tabs; }
    ChatTab* tab(int index);
    const ChatTab* tab(int index) const;

    int activeTabIndex() const { return m_activeTabIndex; }
    void setActiveTabIndex(int index);
    ChatTab* activeTab();

    // Channel operations
    void setChannelFavorite(int index, bool favorite);
    void refreshChannelInfo(int index);

    // Message operations
    void sendMessage(int index, const QString& message);
    void sendReply(int index, const QString& message, const QString& replyToId);

    // Account operations
    QList<int> getTabsUsingAccount(int accountId) const;
    void setTabToAnonymous(int index);
    void updateAccountColor(int accountId, const QColor& color);

    // Emote cache access
    EmoteCache* emoteCache() { return EmoteCache::instance(); }

signals:
    void tabOpened(int index);
    void tabClosed(int index);
    void tabMoved(int from, int to);
    void activeTabChanged(int index);
    void tabUpdated(int index);

    void messageReceived(int tabIndex, const ChatMessage& message);
    void eventReceived(int tabIndex, ChatEventPtr event);
    void connectionStateChanged(int tabIndex, ConnectionState state);
    void messagesUpdated(int tabIndex);  // Emitted when messages are re-parsed (e.g., emotes loaded)
    void channelInfoUpdated(int tabIndex, const QUrl& profileImageUrl, bool isLive, int viewerCount);

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onEventReceived(const ConnectionKey& key, ChatEventPtr event);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onSelfUserUpdated(const ConnectionKey& key, const ChatUser& user);
    void onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void onGlobalEmotesLoaded();
    void onChannelEmotesLoaded(const QString& channelId);

private:
    explicit ChatTabManager(QObject* parent = nullptr);
    void loadOpenTabs();
    void saveTabOrder();
    void parseMessageEmotes(ChatMessage& message, const QString& channelId);
    QList<int> findTabsByConnectionKey(const ConnectionKey& key) const;

    static ChatTabManager* s_instance;
    QList<ChatTab> m_tabs;
    int m_activeTabIndex = -1;

    ChannelDao* m_channelDao;
};

#endif // CHAT_TAB_MANAGER_H
