#ifndef CHAT_CONNECTION_MANAGER_H
#define CHAT_CONNECTION_MANAGER_H

#include <QObject>
#include <QHash>
#include <QSet>
#include <QList>
#include <QQueue>
#include <QTimer>
#include <QDateTime>
#include "core/models/platform_type.h"
#include "core/models/connection_state.h"
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/auth_state.h"
#include "providers/chat_provider.h"
#include "core/models/connection_key.h"

// Pending connection waiting in queue
struct PendingConnection {
    int tabId;
    ConnectionKey key;
    QString channelName;
};

// Connection info stored by the manager
struct ChatConnection {
    ChatProvider* provider = nullptr;
    ConnectionKey key;
    QString channelName;
    QSet<int> subscribers;  // Tab IDs using this connection
    ConnectionState state = ConnectionState::Disconnected;
    ChatUser cachedSelfUser;
    bool hasCachedSelfUser = false;
    QList<ChatMessage> messages;  // Shared message history
    QSet<QString> timedOutUsers;  // Users currently timed out/banned
    bool historyRestored = false;  // Messages from the log were looked for
};

class ChatConnectionManager : public QObject {
    Q_OBJECT

public:
    static ChatConnectionManager* instance();
    // Deletes the shared instance and all its connections. Must run before
    // QApplication is destroyed, because the providers' HTTP threads still use it.
    static void shutdown();
    ~ChatConnectionManager() override;

    // Subscribe a tab to a connection (creates if needed)
    void subscribe(int tabId, const ConnectionKey& key, const QString& channelName);

    // Unsubscribe a tab from a connection (destroys if no subscribers left)
    void unsubscribe(int tabId, const ConnectionKey& key);

    // Get connection for a tab's key
    ChatConnection* getConnection(const ConnectionKey& key);
    const ChatConnection* getConnection(const ConnectionKey& key) const;

    // Send message through a connection
    void sendMessage(const ConnectionKey& key, const QString& message);
    void sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId);
    // Writes a message sent through this connection to the chat log, unless it wasn't sent or
    // another connection to the channel receives and logs it
    void logOwnMessage(const ConnectionKey& key, const ChatMessage& message);

    // Reconnect a connection (e.g., after auth change)
    void reconnect(const ConnectionKey& key);

    // Update auth for a connection
    void updateAuth(const ConnectionKey& key, AuthStatePtr authState);

    // Get cached self user for a connection
    ChatUser getCachedSelfUser(const ConnectionKey& key) const;
    bool hasCachedSelfUser(const ConnectionKey& key) const;

    // Message access
    const QList<ChatMessage>& messages(const ConnectionKey& key) const;
    void appendMessage(const ConnectionKey& key, const ChatMessage& message);
    void clearMessages(const ConnectionKey& key);
    void markMessageDeleted(const ConnectionKey& key, const QString& messageId);

    // Timed out users
    bool isUserTimedOut(const ConnectionKey& key, const QString& userId) const;

    // Get all active connection keys
    QList<ConnectionKey> allConnectionKeys() const;

    // Get mutable messages for re-parsing (use with care)
    QList<ChatMessage>* mutableMessages(const ConnectionKey& key);

signals:
    // These signals include the connection key so ChatTabManager can route to correct tabs
    void messageReceived(const ConnectionKey& key, const ChatMessage& message);
    void eventReceived(const ConnectionKey& key, ChatEventPtr event);
    void historyRestored(const ConnectionKey& key);  // messages() now starts with logged ones
    void connectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void selfUserUpdated(const ConnectionKey& key, const ChatUser& user);
    void channelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void channelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId);

private slots:
    void onMessageReceived(const ChatMessage& message);
    void onEventReceived(ChatEventPtr event);
    void onConnectionStateChanged(ConnectionState state);
    void onSelfUserUpdated(const ChatUser& user);
    void onChannelInfoUpdated(const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void onChannelIdResolved(const QString& numericId);
    void onAuthStateChanged(PlatformType platform);

private slots:
    void processConnectionQueue();

private:
    explicit ChatConnectionManager(QObject* parent = nullptr);
    ChatProvider* createProvider(PlatformType platform);
    void restoreHistory(const ConnectionKey& key);
    ConnectionKey findKeyByProvider(ChatProvider* provider) const;
    bool canConnectNow(PlatformType platform) const;
    void startConnection(int tabId, const ConnectionKey& key, const QString& channelName);

    static ChatConnectionManager* s_instance;
    QHash<ConnectionKey, ChatConnection> m_connections;

    // Connection rate limiting
    QQueue<PendingConnection> m_pendingConnections;
    QTimer* m_connectionTimer;
    QHash<PlatformType, qint64> m_lastConnectionTime;
    int m_connectingCount = 0;
};

#endif // CHAT_CONNECTION_MANAGER_H
