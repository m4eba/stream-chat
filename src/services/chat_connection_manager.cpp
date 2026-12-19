#include "chat_connection_manager.h"
#include "account_manager.h"
#include "chat_history.h"
#include "chat_logger.h"
#include "live_filters.h"
#include "settings_manager.h"
#include "core/logging.h"
#include "database/account_dao.h"
#include "providers/twitch/twitch_chat_provider.h"
#include "providers/kick/kick_chat_provider.h"

ChatConnectionManager* ChatConnectionManager::s_instance = nullptr;

ChatConnectionManager* ChatConnectionManager::instance()
{
    if (!s_instance) {
        s_instance = new ChatConnectionManager();
    }
    return s_instance;
}

void ChatConnectionManager::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

ChatConnectionManager::~ChatConnectionManager()
{
    for (const auto& connection : std::as_const(m_connections)) {
        if (!connection.provider) continue;
        connection.provider->disconnect(this);
        delete connection.provider;
    }
}

ChatConnectionManager::ChatConnectionManager(QObject* parent)
    : QObject(parent)
    , m_connectionTimer(new QTimer(this))
{
    m_connectionTimer->setInterval(100);
    connect(m_connectionTimer, &QTimer::timeout, this, &ChatConnectionManager::processConnectionQueue);
    m_connectionTimer->start();

    // Update provider auth states when tokens are refreshed
    connect(AccountManager::instance(), &AccountManager::authStateChanged,
            this, &ChatConnectionManager::onAuthStateChanged);
}

void ChatConnectionManager::subscribe(int tabId, const ConnectionKey& key, const QString& channelName)
{
    if (key.isFilter()) LiveFilters::instance()->subscribe(tabId, key);
    if (key.isQuery()) return;
    if (m_connections.contains(key)) {
        // Connection exists, just add subscriber
        m_connections[key].subscribers.insert(tabId);
        qCDebug(lcChat) << "[ConnectionManager] Tab" << tabId << "subscribed to existing connection"
                        << key.channelId << "account:" << key.accountId
                        << "subscribers:" << m_connections[key].subscribers.size();
        return;
    }

    // Check if we can connect immediately or need to queue
    if (canConnectNow(key.platform)) {
        startConnection(tabId, key, channelName);
    } else {
        // Queue the connection
        m_pendingConnections.enqueue({tabId, key, channelName});
        qCDebug(lcChat) << "[ConnectionManager] Queued connection for" << key.channelId
                        << "platform:" << static_cast<int>(key.platform)
                        << "queue size:" << m_pendingConnections.size();
    }
}

bool ChatConnectionManager::canConnectNow(PlatformType platform) const
{
    SettingsManager* settings = SettingsManager::instance();

    // Check concurrent connection limit
    if (m_connectingCount >= settings->maxConcurrentConnections()) {
        return false;
    }

    // Check platform-specific delay
    int delayMs = (platform == PlatformType::Kick)
        ? settings->kickConnectionDelayMs()
        : settings->twitchConnectionDelayMs();

    if (delayMs <= 0) {
        return true;
    }

    qint64 lastTime = m_lastConnectionTime.value(platform, 0);
    qint64 now = QDateTime::currentMSecsSinceEpoch();

    return (now - lastTime) >= delayMs;
}

void ChatConnectionManager::startConnection(int tabId, const ConnectionKey& key, const QString& channelName)
{
    // Create new connection
    ChatConnection conn;
    conn.key = key;
    conn.channelName = channelName;
    conn.subscribers.insert(tabId);
    conn.state = ConnectionState::Connecting;  // Set initial state
    conn.provider = createProvider(key.platform);

    if (conn.provider) {
        // Set auth state
        if (key.accountId > 0) {
            AccountDao accountDao;
            AccountRecord account = accountDao.getAccountById(key.accountId);
            conn.provider->setAuthState(accountDao.toAuthState(account));
        } else {
            conn.provider->setAuthState(AccountManager::instance()->getAuthState(key.platform));
        }

        // Connect signals
        connect(conn.provider, &ChatProvider::messageReceived,
                this, &ChatConnectionManager::onMessageReceived);
        connect(conn.provider, &ChatProvider::eventReceived,
                this, &ChatConnectionManager::onEventReceived);
        connect(conn.provider, &ChatProvider::connectionStateChanged,
                this, &ChatConnectionManager::onConnectionStateChanged);
        connect(conn.provider, &ChatProvider::selfUserUpdated,
                this, &ChatConnectionManager::onSelfUserUpdated);
        connect(conn.provider, &ChatProvider::channelInfoUpdated,
                this, &ChatConnectionManager::onChannelInfoUpdated);
        connect(conn.provider, &ChatProvider::channelIdResolved,
                this, &ChatConnectionManager::onChannelIdResolved);

        // Connect raw logging signal
        connect(conn.provider, &ChatProvider::rawMessageReceived,
                this, [platform = key.platform, channelName](const QString& rawData) {
            ChatLogger::instance()->logRaw(platform, channelName, rawData);
        });

        // Track connection timing
        m_connectingCount++;
        m_lastConnectionTime[key.platform] = QDateTime::currentMSecsSinceEpoch();

        // Insert connection BEFORE calling connectToChannel so signals can find it
        m_connections.insert(key, conn);

        qCDebug(lcChat) << "[ConnectionManager] Started connection for" << key.channelId
                        << "account:" << key.accountId << "tab:" << tabId
                        << "connecting:" << m_connectingCount;

        // Connect to channel (may emit signals immediately)
        conn.provider->connectToChannel(key.channelId, channelName);
    } else {
        m_connections.insert(key, conn);
    }
}

void ChatConnectionManager::processConnectionQueue()
{
    if (m_pendingConnections.isEmpty()) {
        return;
    }

    // Process pending connections that can now start
    QQueue<PendingConnection> stillPending;

    while (!m_pendingConnections.isEmpty()) {
        PendingConnection pending = m_pendingConnections.dequeue();

        // Check if connection already exists (another tab may have subscribed)
        if (m_connections.contains(pending.key)) {
            m_connections[pending.key].subscribers.insert(pending.tabId);
            qCDebug(lcChat) << "[ConnectionManager] Pending tab" << pending.tabId
                            << "joined existing connection" << pending.key.channelId;
            continue;
        }

        if (canConnectNow(pending.key.platform)) {
            startConnection(pending.tabId, pending.key, pending.channelName);
        } else {
            stillPending.enqueue(pending);
        }
    }

    m_pendingConnections = stillPending;
}

void ChatConnectionManager::unsubscribe(int tabId, const ConnectionKey& key)
{
    if (key.isFilter()) LiveFilters::instance()->unsubscribe(tabId, key);
    for (qsizetype i = m_pendingConnections.size(); i-- > 0;) {
        const auto& pending = m_pendingConnections[i];
        if (pending.tabId == tabId && pending.key == key) m_pendingConnections.removeAt(i);
    }
    if (!m_connections.contains(key)) return;

    ChatConnection& conn = m_connections[key];
    conn.subscribers.remove(tabId);

    qCDebug(lcChat) << "[ConnectionManager] Tab" << tabId << "unsubscribed from" << key.channelId
                    << "remaining subscribers:" << conn.subscribers.size();

    // If no more subscribers, close the connection
    if (conn.subscribers.isEmpty()) {
        if (conn.provider) {
            conn.provider->disconnectFromChannel();
            conn.provider->deleteLater();
        }
        m_connections.remove(key);
        qCDebug(lcChat) << "[ConnectionManager] Closed connection for" << key.channelId
                        << "account:" << key.accountId;
    }
}

ChatConnection* ChatConnectionManager::getConnection(const ConnectionKey& key)
{
    if (m_connections.contains(key)) {
        return &m_connections[key];
    }
    return nullptr;
}

const ChatConnection* ChatConnectionManager::getConnection(const ConnectionKey& key) const
{
    auto it = m_connections.find(key);
    if (it != m_connections.end()) {
        return &it.value();
    }
    return nullptr;
}

void ChatConnectionManager::sendMessage(const ConnectionKey& key, const QString& message)
{
    ChatConnection* conn = getConnection(key);
    if (conn && conn->provider) {
        conn->provider->sendMessage(message);
    }
}

void ChatConnectionManager::sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    ChatConnection* conn = getConnection(key);
    if (conn && conn->provider) {
        conn->provider->sendReply(message, replyToId);
    }
}

void ChatConnectionManager::logOwnMessage(const ConnectionKey& key, const ChatMessage& message)
{
    const ChatConnection* conn = getConnection(key);
    if (!conn || conn->state != ConnectionState::Connected) return;
    for (const ChatConnection& other : std::as_const(m_connections)) {
        if (other.key != key && other.key.platform == key.platform &&
            other.state == ConnectionState::Connected &&
            other.channelName.compare(conn->channelName, Qt::CaseInsensitive) == 0) return;
    }
    ChatLogger::instance()->logMessage(key.platform, conn->channelName, message);
}

void ChatConnectionManager::reconnect(const ConnectionKey& key)
{
    ChatConnection* conn = getConnection(key);
    if (conn && conn->provider) {
        conn->provider->disconnectFromChannel();
        conn->provider->connectToChannel(key.channelId, conn->channelName);
    }
}

void ChatConnectionManager::updateAuth(const ConnectionKey& key, AuthStatePtr authState)
{
    ChatConnection* conn = getConnection(key);
    if (conn && conn->provider) {
        conn->provider->disconnectFromChannel();
        conn->provider->setAuthState(authState);
        conn->provider->connectToChannel(key.channelId, conn->channelName);
    }
}

ChatUser ChatConnectionManager::getCachedSelfUser(const ConnectionKey& key) const
{
    const ChatConnection* conn = getConnection(key);
    if (conn && conn->hasCachedSelfUser) {
        return conn->cachedSelfUser;
    }
    return ChatUser();
}

bool ChatConnectionManager::hasCachedSelfUser(const ConnectionKey& key) const
{
    const ChatConnection* conn = getConnection(key);
    return conn && conn->hasCachedSelfUser;
}

const QList<ChatMessage>& ChatConnectionManager::messages(const ConnectionKey& key) const
{
    static const QList<ChatMessage> empty;
    const ChatConnection* conn = getConnection(key);
    if (conn) {
        return conn->messages;
    }
    return empty;
}

void ChatConnectionManager::appendMessage(const ConnectionKey& key, const ChatMessage& message)
{
    ChatConnection* conn = getConnection(key);
    if (conn) {
        // Enforce message history limit
        const int limit = qMax(1, SettingsManager::instance()->messageHistoryLimit());
        while (conn->messages.size() >= limit) {
            conn->messages.removeFirst();
        }
        conn->messages.append(message);
    }
}

void ChatConnectionManager::clearMessages(const ConnectionKey& key)
{
    ChatConnection* conn = getConnection(key);
    if (conn) {
        conn->messages.clear();
    }
}

void ChatConnectionManager::markMessageDeleted(const ConnectionKey& key, const QString& messageId)
{
    ChatConnection* conn = getConnection(key);
    if (conn) {
        for (ChatMessage& msg : conn->messages) {
            if (msg.id() == messageId) {
                msg.setDeleted(true);
                break;
            }
        }
    }
}

bool ChatConnectionManager::isUserTimedOut(const ConnectionKey& key, const QString& userId) const
{
    const ChatConnection* conn = getConnection(key);
    if (conn) {
        return conn->timedOutUsers.contains(userId);
    }
    return false;
}

QList<ConnectionKey> ChatConnectionManager::allConnectionKeys() const
{
    return m_connections.keys();
}

QList<ChatMessage>* ChatConnectionManager::mutableMessages(const ConnectionKey& key)
{
    ChatConnection* conn = getConnection(key);
    if (conn) {
        return &conn->messages;
    }
    return nullptr;
}

ChatProvider* ChatConnectionManager::createProvider(PlatformType platform)
{
    switch (platform) {
        case PlatformType::Twitch: {
            auto* provider = new TwitchChatProvider(this);
            provider->setClientId(SettingsManager::instance()->twitchClientId());
            return provider;
        }
        case PlatformType::Kick:
            return new KickChatProvider(this);
        case PlatformType::YouTube:
            return nullptr; // Not implemented
    }
    return nullptr;
}

ConnectionKey ChatConnectionManager::findKeyByProvider(ChatProvider* provider) const
{
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        if (it->provider == provider) {
            return it.key();
        }
    }
    return ConnectionKey{};
}

void ChatConnectionManager::onMessageReceived(const ChatMessage& message)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey key = findKeyByProvider(provider);

    if (!key.channelId.isEmpty()) {
        // Log message to file
        ChatLogger::instance()->logMessage(key.platform, m_connections[key].channelName, message);

        // Cache user info if this message is from the logged-in account
        if (key.accountId > 0) {
            AccountDao accountDao;
            AccountRecord account = accountDao.getAccountById(key.accountId);
            if (message.user().id() == account.userId ||
                message.user().username().toLower() == account.username.toLower()) {
                m_connections[key].cachedSelfUser = message.user();
                m_connections[key].hasCachedSelfUser = true;
            }
        }

        emit messageReceived(key, message);
    }
}

void ChatConnectionManager::onEventReceived(ChatEventPtr event)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey key = findKeyByProvider(provider);

    if (!key.channelId.isEmpty()) {
        ChatConnection& conn = m_connections[key];

        // Log event to file
        ChatLogger::instance()->logEvent(key.platform, conn.channelName, event);

        // Handle timeout/ban tracking
        if (event->type() == ChatEventType::Timeout || event->type() == ChatEventType::Ban) {
            QString userId;
            if (auto* timeout = dynamic_cast<TimeoutEvent*>(event.data())) {
                userId = timeout->userId();
            } else if (auto* ban = dynamic_cast<BanEvent*>(event.data())) {
                userId = ban->userId();
            }

            if (!userId.isEmpty()) {
                conn.timedOutUsers.insert(userId);
            }
        } else if (event->type() == ChatEventType::Unban) {
            if (auto* unban = dynamic_cast<UnbanEvent*>(event.data())) {
                conn.timedOutUsers.remove(unban->userId());
            }
        } else if (event->type() == ChatEventType::MessageDeleted) {
            if (auto* deleted = dynamic_cast<MessageDeletedEvent*>(event.data())) {
                markMessageDeleted(key, deleted->messageId());
            }
        } else if (event->type() == ChatEventType::ChatCleared) {
            clearMessages(key);
        }

        emit eventReceived(key, event);
    }
}

void ChatConnectionManager::onConnectionStateChanged(ConnectionState state)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey key = findKeyByProvider(provider);

    if (!key.channelId.isEmpty()) {
        ConnectionState oldState = m_connections[key].state;
        m_connections[key].state = state;

        // Decrement connecting count when transitioning from Connecting
        if (oldState == ConnectionState::Connecting && state != ConnectionState::Connecting) {
            if (m_connectingCount > 0) {
                m_connectingCount--;
                qCDebug(lcChat) << "[ConnectionManager]" << key.channelId
                                << "finished connecting, count:" << m_connectingCount;
            }
        }

        // Only now: Kick's subscriber badges arrive while connecting
        if (oldState == ConnectionState::Connecting && state != ConnectionState::Connecting) {
            restoreHistory(key);
        }

        emit connectionStateChanged(key, state);
    }
}

void ChatConnectionManager::restoreHistory(const ConnectionKey& key)
{
    ChatConnection& conn = m_connections[key];
    if (conn.historyRestored) return;
    conn.historyRestored = true;

    const QList<ChatMessage> logged = ChatHistory::load(conn.provider, conn.channelName);
    if (logged.isEmpty()) return;
    conn.messages = logged + conn.messages;
    emit historyRestored(key);
}

void ChatConnectionManager::onSelfUserUpdated(const ChatUser& user)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey key = findKeyByProvider(provider);

    if (!key.channelId.isEmpty()) {
        m_connections[key].cachedSelfUser = user;
        m_connections[key].hasCachedSelfUser = true;
        emit selfUserUpdated(key, user);
    }
}

void ChatConnectionManager::onChannelInfoUpdated(const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey key = findKeyByProvider(provider);

    if (!key.channelId.isEmpty()) {
        emit channelInfoUpdated(key, profileImageUrl, isLive, viewerCount);
    }
}

void ChatConnectionManager::onChannelIdResolved(const QString& numericId)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    ConnectionKey oldKey = findKeyByProvider(provider);

    if (oldKey.channelId.isEmpty() || oldKey.channelId == numericId) {
        return; // No change needed
    }

    qCDebug(lcChat) << "[ConnectionManager] Channel ID resolved from" << oldKey.channelId << "to" << numericId;

    // Update the connection with new key
    if (m_connections.contains(oldKey)) {
        ChatConnection conn = m_connections.take(oldKey);
        conn.key.channelId = numericId;
        m_connections.insert(conn.key, conn);

        // Emit signal so ChatTabManager can update the database
        emit channelIdResolved(oldKey, numericId);
    }
}

void ChatConnectionManager::onAuthStateChanged(PlatformType platform)
{
    // Update auth state on all active connections for this platform
    AccountDao accountDao;
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        const ConnectionKey& key = it.key();
        ChatConnection& conn = it.value();
        if (key.platform == platform && key.accountId > 0 && conn.provider) {
            AccountRecord account = accountDao.getAccountById(key.accountId);
            if (account.id > 0) {
                qCDebug(lcChat) << "[ConnectionManager] Updating auth state for"
                                << key.channelId << "account:" << key.accountId;
                conn.provider->setAuthState(accountDao.toAuthState(account));
            }
        }
    }
}
