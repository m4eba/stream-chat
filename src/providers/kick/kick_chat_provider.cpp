#include "kick_chat_provider.h"
#include "core/logging.h"
#include "core/models/auth_state.h"
#include "database/database.h"
#include "services/http_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSqlQuery>
#include <QSqlError>

const QString KickChatProvider::PUSHER_URL =
    QStringLiteral("wss://ws-us2.pusher.com/app/34bf7a0ff419a2a775b9?protocol=7&client=js&version=8.4.0&flash=false");

KickChatProvider::KickChatProvider(QObject* parent)
    : KickChatProvider(QUrl(qEnvironmentVariableIsEmpty("STREAMCHAT_KICK_WS_URL")
                               ? PUSHER_URL : qEnvironmentVariable("STREAMCHAT_KICK_WS_URL")),
                       QUrl("https://kick.com/api/v2/channels/"),
                       QUrl("https://api.kick.com/public/v1/chat"), parent)
{
}

KickChatProvider::KickChatProvider(const QUrl& websocketUrl, const QUrl& channelApiUrl,
                                 const QUrl& chatApiUrl, QObject* parent)
    : ChatProvider(parent)
    , m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
    , m_reconnectTimer(new QTimer(this))
    , m_heartbeatTimer(new QTimer(this))
    , m_websocketUrl(websocketUrl)
    , m_channelApiUrl(channelApiUrl)
    , m_chatApiUrl(chatApiUrl)
{
    QObject::connect(m_webSocket, &QWebSocket::connected, this, &KickChatProvider::onConnected);
    QObject::connect(m_webSocket, &QWebSocket::disconnected, this, &KickChatProvider::onDisconnected);
    QObject::connect(m_webSocket, &QWebSocket::textMessageReceived, this, &KickChatProvider::onTextMessageReceived);
    QObject::connect(m_webSocket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this, &KickChatProvider::onError);

    m_heartbeatTimer->setSingleShot(true);
    connect(m_heartbeatTimer, &QTimer::timeout, this, [this]() {
        if (m_waitingForPong) {
            m_webSocket->abort();
            return;
        }
        m_waitingForPong = true;
        m_webSocket->sendTextMessage(QStringLiteral("{\"event\":\"pusher:ping\",\"data\":{}}"));
        m_heartbeatTimer->start(30000);
    });
    m_reconnectTimer->setSingleShot(true);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, &KickChatProvider::reconnectToChannel);
}

KickChatProvider::~KickChatProvider()
{
    disconnectFromChannel();
}

void KickChatProvider::setAuthState(AuthStatePtr authState)
{
    m_authState = authState;
}

void KickChatProvider::connectToChannel(const QString& channelId, const QString& channelName)
{
    qCDebug(lcKick) << "[Kick] connectToChannel called - channelId:" << channelId << "channelName:" << channelName;

    disconnectFromChannel();
    m_shouldReconnect = true;
    ++m_connectionGeneration;
    m_chatroomId.clear();
    m_broadcasterUserId.clear();
    m_subscriberBadges.clear();
    m_channelId = channelId;
    m_channelName = channelName.toLower();
    m_reconnectAttempts = 0;

    setConnectionState(ConnectionState::Connecting);

    // First, fetch channel info to get chatroom ID
    fetchChannelInfo();
}

void KickChatProvider::setChannel(const QString& channelId, const QString& channelName)
{
    m_channelId = channelId;
    m_channelName = channelName.toLower();
}

void KickChatProvider::fetchChannelInfo()
{
    // Check cache first
    QSqlQuery query(Database::instance()->db());
    query.prepare("SELECT chatroom_id, channel_id, broadcaster_user_id, subscriber_badges FROM kick_channel_cache WHERE channel_name = ? AND cached_at >= strftime('%s', 'now') - 3600");
    query.addBindValue(m_channelName);

    const bool cached = query.exec() && query.next();
    const auto badgeData = cached ? QJsonDocument::fromJson(query.value(3).toByteArray()) : QJsonDocument();
    if (cached && badgeData.isArray() && query.value(0).toLongLong() > 0 &&
        query.value(1).toLongLong() > 0 && query.value(2).toLongLong() > 0) {
        m_chatroomId = query.value(0).toString();
        m_channelId = query.value(1).toString();
        m_broadcasterUserId = query.value(2).toString();
        m_subscriberBadges = KickMessage::parseSubscriberBadges(badgeData.array());

        qCDebug(lcKick) << "[Kick]" << m_channelName << "Using cached chatroom ID:" << m_chatroomId;

        // Connect directly to Pusher WebSocket
        qCDebug(lcKick) << "[Kick]" << m_channelName << "Opening WebSocket to Pusher...";
        m_webSocket->open(m_websocketUrl);
        return;
    }

    qCDebug(lcKick) << "[Kick]" << m_channelName << "No cache, fetching from API...";

    // Use Kick web API with browser impersonation to bypass bot detection
    QUrl channelUrl = m_channelApiUrl;
    channelUrl.setPath(channelUrl.path() + m_channelName);
    const QString url = channelUrl.toString();
    const quint64 generation = m_connectionGeneration;

    HttpHandler::instance()->getImpersonated(url, this, [this, generation](HttpHandler::Result result, const QByteArray& response) {
        if (!m_shouldReconnect || generation != m_connectionGeneration) return;
        if (result != HttpHandler::Result::Success) {
            qCDebug(lcKick) << "[Kick]" << m_channelName << "HTTP error";
            emit errorOccurred("Failed to fetch channel info");
            setConnectionState(ConnectionState::Error);
            return;
        }

        qCDebug(lcKick) << "[Kick]" << m_channelName << "response size:" << response.size();

        QJsonDocument doc = QJsonDocument::fromJson(response);
        if (doc.isNull() || !doc.isObject()) {
            qCDebug(lcKick) << "[Kick]" << m_channelName << "Invalid JSON";
            emit errorOccurred("Invalid JSON response from Kick API");
            setConnectionState(ConnectionState::Error);
            return;
        }

        QJsonObject obj = doc.object();

        // Check for error response - only "error" key indicates failure
        if (obj.contains("error")) {
            QString error = obj["error"].toString();
            qCDebug(lcKick) << "[Kick]" << m_channelName << "API error:" << error;
            emit errorOccurred("Kick API error: " + error);
            setConnectionState(ConnectionState::Error);
            return;
        }

        m_chatroomId = QString::number(obj["chatroom"].toObject()["id"].toInteger());
        m_channelId = QString::number(obj["id"].toInteger());
        m_broadcasterUserId = QString::number(obj["user_id"].toInteger());

        if (m_chatroomId.toLongLong() <= 0 || m_channelId.toLongLong() <= 0 ||
            m_broadcasterUserId.toLongLong() <= 0) {
            setConnectionState(ConnectionState::Error);
            emit errorOccurred("Kick API returned invalid channel identifiers");
            return;
        }

        // Save to cache
        QSqlQuery cacheQuery(Database::instance()->db());
        cacheQuery.prepare(R"(
            INSERT OR REPLACE INTO kick_channel_cache (channel_name, chatroom_id, channel_id, broadcaster_user_id, cached_at, subscriber_badges)
            VALUES (?, ?, ?, ?, strftime('%s', 'now'), ?)
        )");
        cacheQuery.addBindValue(m_channelName);
        cacheQuery.addBindValue(m_chatroomId);
        cacheQuery.addBindValue(m_channelId);
        cacheQuery.addBindValue(m_broadcasterUserId);
        const auto subBadges = obj["subscriber_badges"].toArray();
        cacheQuery.addBindValue(QString::fromUtf8(QJsonDocument(subBadges).toJson(QJsonDocument::Compact)));
        if (!cacheQuery.exec()) {
            qCDebug(lcKick) << "[Kick]" << m_channelName << "Failed to cache channel info:" << cacheQuery.lastError().text();
        } else {
            qCDebug(lcKick) << "[Kick]" << m_channelName << "Cached chatroom ID:" << m_chatroomId;
        }

        // Extract profile image and live status
        QJsonObject userObj = obj["user"].toObject();
        QString profilePic = userObj["profile_pic"].toString();
        QUrl profileImageUrl = profilePic.isEmpty() ? QUrl() : QUrl(profilePic);

        // Check livestream object - may be null when offline
        QJsonValue livestreamVal = obj["livestream"];
        bool isLive = false;
        int viewerCount = 0;
        if (!livestreamVal.isNull() && livestreamVal.isObject()) {
            QJsonObject livestream = livestreamVal.toObject();
            isLive = livestream["is_live"].toBool();
            viewerCount = livestream["viewer_count"].toInt();
        }

        qCDebug(lcKick) << "[Kick]" << m_channelName << "Profile pic:" << profileImageUrl.toString();
        qCDebug(lcKick) << "[Kick]" << m_channelName << "Is live:" << isLive << "Viewers:" << viewerCount;

        // Emit channel info signal
        emit channelInfoUpdated(profileImageUrl, isLive, viewerCount);

        // Parse subscriber badges
        m_subscriberBadges = KickMessage::parseSubscriberBadges(subBadges);

        qCDebug(lcKick) << "[Kick] Channel:" << m_channelName << "ID:" << m_channelId << "Chatroom:" << m_chatroomId;

        // Now connect to Pusher WebSocket
        qCDebug(lcKick) << "[Kick]" << m_channelName << "Opening WebSocket to Pusher...";
        m_webSocket->open(m_websocketUrl);
    }, "chrome136");
}

void KickChatProvider::disconnectFromChannel()
{
    m_shouldReconnect = false;
    ++m_connectionGeneration;
    m_reconnectTimer->stop();
    m_heartbeatTimer->stop();
    setConnectionState(ConnectionState::Disconnected);

    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->abort();
    }

    setConnectionState(ConnectionState::Disconnected);
}

void KickChatProvider::reconnectToChannel()
{
    if (!m_shouldReconnect) return;
    m_heartbeatTimer->stop();
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        m_shouldReconnect = false;
        setConnectionState(ConnectionState::Error);
        emit errorOccurred("Maximum reconnection attempts reached");
        return;
    }
    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->abort();
        return;
    }
    setConnectionState(ConnectionState::Reconnecting);
    m_waitingForPong = false;
    m_webSocket->open(m_websocketUrl);
}

void KickChatProvider::sendMessage(const QString& message)
{
    sendChatRequest(message, QString());
}

void KickChatProvider::sendReply(const QString& message, const QString& replyToId)
{
    sendChatRequest(message, replyToId);
}

void KickChatProvider::setConnectionState(ConnectionState state)
{
    if (m_connectionState != state) {
        qCDebug(lcKick) << "[Kick]" << m_channelName << "state:" << static_cast<int>(m_connectionState) << "->" << static_cast<int>(state);
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

void KickChatProvider::onConnected()
{
    qCDebug(lcKick) << "[Kick]" << m_channelName << "WebSocket connected, waiting for pusher:connection_established";
    // Don't subscribe here - wait for pusher:connection_established event
}

void KickChatProvider::subscribeToChatroom()
{
    if (m_chatroomId.isEmpty()) {
        qCDebug(lcKick) << "[Kick] No chatroom ID available";
        emit errorOccurred("No chatroom ID available");
        return;
    }

    // Subscribe to the chatroom channel
    QJsonObject subscribeMsg;
    subscribeMsg["event"] = "pusher:subscribe";
    QJsonObject data;
    data["auth"] = "";
    data["channel"] = "chatrooms." + m_chatroomId + ".v2";
    subscribeMsg["data"] = data;

    QString msg = QJsonDocument(subscribeMsg).toJson(QJsonDocument::Compact);
    qCDebug(lcKick) << "[Kick] Subscribing to chatroom:" << m_chatroomId;
    m_webSocket->sendTextMessage(msg);

}

void KickChatProvider::onDisconnected()
{
    qCDebug(lcKick) << "[Kick]" << m_channelName << "WebSocket disconnected";
    m_heartbeatTimer->stop();
    if (!m_shouldReconnect || m_reconnectTimer->isActive()) return;
    setConnectionState(ConnectionState::Reconnecting);
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        reconnectToChannel();
        return;
    }
    const int delay = qMin(1000 * (1 << m_reconnectAttempts++), 30000);
    m_reconnectTimer->start(delay);
}

void KickChatProvider::onError(QAbstractSocket::SocketError error)
{
    qCDebug(lcKick) << "[Kick]" << m_channelName << "WebSocket error:" << error << m_webSocket->errorString();
    emit errorOccurred(m_webSocket->errorString());
    if (m_webSocket->state() == QAbstractSocket::UnconnectedState) onDisconnected();
}

void KickChatProvider::onTextMessageReceived(const QString& message)
{
    emit rawMessageReceived(message);

    QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    QJsonObject obj = doc.object();

    QString event = obj["event"].toString();
    qCDebug(lcKick) << "[Kick] Received event:" << event;

    const QJsonObject data = KickMessage::frameData(obj);
    if (event.startsWith("App\\Events\\") && obj.contains("channel") &&
        obj["channel"].toString() != "chatrooms." + m_chatroomId + ".v2") return;
    if (event == "pusher:ping") {
        m_webSocket->sendTextMessage(QStringLiteral("{\"event\":\"pusher:pong\",\"data\":{}}"));
    } else if (event == "pusher:pong") {
        m_waitingForPong = false;
        m_heartbeatTimer->start(60000);
    } else if (event == "pusher:connection_established") {
        m_waitingForPong = false;
        const int timeout = qBound(1, data["activity_timeout"].toInt(60), 120);
        m_heartbeatTimer->start(timeout * 1000);
        subscribeToChatroom();
    } else if (event == "pusher:error") {
        m_shouldReconnect = false;
        m_heartbeatTimer->stop();
        setConnectionState(ConnectionState::Error);
        emit errorOccurred(data["message"].toString("Pusher connection error"));
        m_webSocket->abort();
    } else if (event == "pusher_internal:subscription_succeeded") {
        if (obj["channel"].toString() == "chatrooms." + m_chatroomId + ".v2") {
            setConnectionState(ConnectionState::Connected);
            m_reconnectAttempts = 0;
        }
    }
    else if (event == "App\\Events\\ChatMessageEvent") {
        if (const auto message = KickMessage::parse(data, m_channelId, m_subscriberBadges))
            emit messageReceived(*message);
    }
    else if (event == "App\\Events\\MessageDeletedEvent") {
        QString messageId = data["message"].toObject()["id"].toString();
        auto deleteEvent = QSharedPointer<MessageDeletedEvent>::create(
            m_channelId, PlatformType::Kick, messageId
        );
        emit eventReceived(deleteEvent);
    }
    else if (event == "App\\Events\\UserBannedEvent") {
        QString userId = QString::number(data["user"].toObject()["id"].toInteger());
        QString username = data["user"].toObject()["username"].toString();

        auto banEvent = QSharedPointer<BanEvent>::create(
            m_channelId, PlatformType::Kick, userId, username
        );
        emit eventReceived(banEvent);
    }
}

QList<ChatMessage> KickChatProvider::parseRawLog(const QStringList& lines)
{
    QList<ChatMessage> messages;
    for (const QString& line : lines) {
        const QJsonObject frame = QJsonDocument::fromJson(line.toUtf8()).object();
        const QString event = frame["event"].toString();
        if (event == "App\\Events\\ChatMessageEvent") {
            const auto message = KickMessage::parse(KickMessage::frameData(frame), m_channelId, m_subscriberBadges);
            if (message) messages.append(*message);
        } else if (event == "App\\Events\\MessageDeletedEvent") {
            markDeleted(messages, KickMessage::frameData(frame)["message"].toObject()["id"].toString());
        }
    }
    return messages;
}
