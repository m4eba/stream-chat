#include "kick_chat_provider.h"
#include "kick_badge_svgs.h"
#include "core/logging.h"
#include "core/models/auth_state.h"
#include "services/curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>
#include <QRegularExpression>
#include <QNetworkRequest>
#include <QNetworkReply>

const QString KickChatProvider::PUSHER_URL = "wss://ws-us2.pusher.com/app/32cbd69e4b950bf97679?protocol=7&client=js&version=8.4.0-rc2&flash=false";
const QString KickChatProvider::PROXY_URL = "http://localhost:8688";

KickChatProvider::KickChatProvider(QObject* parent)
    : ChatProvider(parent)
    , m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
    , m_reconnectTimer(new QTimer(this))
    , m_networkManager(new QNetworkAccessManager(this))
{
    QObject::connect(m_webSocket, &QWebSocket::connected, this, &KickChatProvider::onConnected);
    QObject::connect(m_webSocket, &QWebSocket::disconnected, this, &KickChatProvider::onDisconnected);
    QObject::connect(m_webSocket, &QWebSocket::textMessageReceived, this, &KickChatProvider::onTextMessageReceived);
    QObject::connect(m_webSocket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this, &KickChatProvider::onError);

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
    if (m_connectionState == ConnectionState::Connected ||
        m_connectionState == ConnectionState::Connecting) {
        disconnectFromChannel();
    }

    m_channelId = channelId;
    m_channelName = channelName.toLower();
    m_reconnectAttempts = 0;

    setConnectionState(ConnectionState::Connecting);

    // First, fetch channel info to get chatroom ID
    fetchChannelInfo();
}

void KickChatProvider::fetchChannelInfo()
{
    QString url = "https://kick.com/api/v2/channels/" + m_channelName;

    CurlMultiHandler::instance()->getImpersonated(url, [this](CURLcode code, const std::string& response) {
        if (code != CURLE_OK) {
            emit errorOccurred("Failed to fetch channel info: " + QString(curl_easy_strerror(code)));
            setConnectionState(ConnectionState::Error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        if (doc.isNull() || !doc.isObject()) {
            emit errorOccurred("Invalid JSON response from Kick API");
            setConnectionState(ConnectionState::Error);
            return;
        }

        QJsonObject obj = doc.object();

        if (obj.contains("error") || obj.contains("message")) {
            emit errorOccurred("Kick API error: " + obj["message"].toString());
            setConnectionState(ConnectionState::Error);
            return;
        }

        m_chatroomId = QString::number(obj["chatroom"].toObject()["id"].toInt());
        m_channelId = QString::number(obj["id"].toInt());
        m_broadcasterUserId = QString::number(obj["user_id"].toInt());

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

        qCDebug(lcKick) << "[Kick] User object keys:" << userObj.keys();
        qCDebug(lcKick) << "[Kick] Profile pic:" << profileImageUrl.toString();
        qCDebug(lcKick) << "[Kick] Is live:" << isLive << "Viewers:" << viewerCount;

        // Emit channel info signal
        emit channelInfoUpdated(profileImageUrl, isLive, viewerCount);

        // Parse subscriber badges
        m_subscriberBadges.clear();
        QJsonArray subBadges = obj["subscriber_badges"].toArray();
        for (const QJsonValue& val : subBadges) {
            QJsonObject badgeObj = val.toObject();
            int months = badgeObj["months"].toInt();
            QString imageUrl = badgeObj["badge_image"].toObject()["src"].toString();
            m_subscriberBadges[months] = imageUrl;
            qCDebug(lcKick) << "[Kick] Subscriber badge:" << months << "months ->" << imageUrl;
        }

        qCDebug(lcKick) << "[Kick] Channel:" << m_channelName << "ID:" << m_channelId << "Chatroom:" << m_chatroomId;

        // Now connect to Pusher WebSocket
        qCDebug(lcKick) << "[Kick] Opening WebSocket connection to Pusher...";
        m_webSocket->open(QUrl(PUSHER_URL));
    }, "chrome136");
}

void KickChatProvider::disconnectFromChannel()
{
    m_reconnectTimer->stop();

    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->close();
    }

    setConnectionState(ConnectionState::Disconnected);
}

void KickChatProvider::reconnectToChannel()
{
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        setConnectionState(ConnectionState::Error);
        emit errorOccurred("Maximum reconnection attempts reached");
        return;
    }

    m_reconnectAttempts++;
    setConnectionState(ConnectionState::Reconnecting);

    int delay = qMin(1000 * (1 << m_reconnectAttempts), 30000);
    m_reconnectTimer->start(delay);
}

void KickChatProvider::sendMessage(const QString& message)
{
    if (!m_authState || !m_authState->isAuthenticated()) {
        emit errorOccurred("Sending messages requires authentication");
        return;
    }

    if (m_broadcasterUserId.isEmpty()) {
        emit errorOccurred("No broadcaster ID - channel not connected");
        return;
    }

    auto authState = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authState);
    if (!authState) {
        emit errorOccurred("Invalid authentication state");
        return;
    }

    QString accessToken = authState->accessToken();
    if (accessToken.isEmpty()) {
        emit errorOccurred("No access token available");
        return;
    }

    qCDebug(lcKick) << "[Kick] Sending message to broadcaster:" << m_broadcasterUserId;

    // Send directly to Kick API
    QUrl url("https://api.kick.com/public/v1/chat");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", QString("Bearer %1").arg(accessToken).toUtf8());

    QJsonObject body;
    body["broadcaster_user_id"] = m_broadcasterUserId.toInt();
    body["content"] = message;
    body["type"] = "user";

    QByteArray postData = QJsonDocument(body).toJson();

    QNetworkReply* reply = m_networkManager->post(request, postData);

    connect(reply, &QNetworkReply::finished, this, [this, reply, message]() {
        reply->deleteLater();

        QByteArray responseData = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            qCDebug(lcKick) << "[Kick] Send message failed:" << reply->errorString();
            qCDebug(lcKick) << "[Kick] Response:" << responseData;
            emit errorOccurred("Failed to send message: " + reply->errorString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(responseData);
        QJsonObject obj = doc.object();

        if (obj.contains("error")) {
            qCDebug(lcKick) << "[Kick] Send message error:" << obj["error"].toString();
            emit errorOccurred("Failed to send message: " + obj["error"].toString());
            return;
        }

        qCDebug(lcKick) << "[Kick] Message sent successfully";
    });
}

void KickChatProvider::sendReply(const QString& message, const QString& replyToId)
{
    // Kick API doesn't have a specific reply endpoint - just send as regular message
    Q_UNUSED(replyToId)
    sendMessage(message);
}

void KickChatProvider::setConnectionState(ConnectionState state)
{
    if (m_connectionState != state) {
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

void KickChatProvider::onConnected()
{
    qCDebug(lcKick) << "[Kick] WebSocket connected, waiting for pusher:connection_established";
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

    setConnectionState(ConnectionState::Connected);
    m_reconnectAttempts = 0;
}

void KickChatProvider::onDisconnected()
{
    qCDebug(lcKick) << "[Kick] WebSocket disconnected";
    if (m_connectionState != ConnectionState::Disconnected) {
        reconnectToChannel();
    }
}

void KickChatProvider::onError(QAbstractSocket::SocketError error)
{
    qCDebug(lcKick) << "[Kick] WebSocket error:" << error << m_webSocket->errorString();
    emit errorOccurred(m_webSocket->errorString());
}

void KickChatProvider::onTextMessageReceived(const QString& message)
{
    QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    QJsonObject obj = doc.object();

    QString event = obj["event"].toString();
    qCDebug(lcKick) << "[Kick] Received event:" << event;

    if (event == "pusher:connection_established") {
        qCDebug(lcKick) << "[Kick] Pusher connection established";
        subscribeToChatroom();
    }
    else if (event == "pusher:error") {
        qCDebug(lcKick) << "[Kick] Pusher error raw:" << message;
        // Data might be object or string
        if (obj["data"].isString()) {
            QString dataStr = obj["data"].toString();
            QJsonDocument dataDoc = QJsonDocument::fromJson(dataStr.toUtf8());
            QJsonObject data = dataDoc.object();
            qCDebug(lcKick) << "[Kick] Pusher error:" << data["message"].toString() << "code:" << data["code"].toInt();
        } else {
            QJsonObject data = obj["data"].toObject();
            qCDebug(lcKick) << "[Kick] Pusher error:" << data["message"].toString() << "code:" << data["code"].toInt();
        }
    }
    else if (event == "pusher_internal:subscription_succeeded") {
        qCDebug(lcKick) << "[Kick] Subscription succeeded for channel:" << obj["channel"].toString();
    }
    else if (event == "App\\Events\\ChatMessageEvent") {
        QString dataStr = obj["data"].toString();
        QJsonDocument dataDoc = QJsonDocument::fromJson(dataStr.toUtf8());
        parseMessage(dataDoc.object());
    }
    else if (event == "App\\Events\\MessageDeletedEvent") {
        QString dataStr = obj["data"].toString();
        QJsonDocument dataDoc = QJsonDocument::fromJson(dataStr.toUtf8());
        QJsonObject data = dataDoc.object();

        QString messageId = data["message"].toObject()["id"].toString();
        auto deleteEvent = QSharedPointer<MessageDeletedEvent>::create(
            m_channelId, PlatformType::Kick, messageId
        );
        emit eventReceived(deleteEvent);
    }
    else if (event == "App\\Events\\UserBannedEvent") {
        QString dataStr = obj["data"].toString();
        QJsonDocument dataDoc = QJsonDocument::fromJson(dataStr.toUtf8());
        QJsonObject data = dataDoc.object();

        QString odDd = QString::number(data["user"].toObject()["id"].toInt());
        QString username = data["user"].toObject()["username"].toString();

        auto banEvent = QSharedPointer<BanEvent>::create(
            m_channelId, PlatformType::Kick, odDd, username
        );
        emit eventReceived(banEvent);
    }
}

void KickChatProvider::parseMessage(const QJsonObject& data)
{
    QString messageId = data["id"].toString();
    QString rawContent = data["content"].toString();

    // Parse inline emotes: [emote:ID:NAME] format
    // Replace with just the emote name and track positions
    QList<NativeEmotePosition> nativeEmotes;
    QString content;
    static QRegularExpression emoteRegex(R"(\[emote:(\d+):([^\]]+)\])");

    int lastPos = 0;
    QRegularExpressionMatchIterator it = emoteRegex.globalMatch(rawContent);
    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        // Add text before emote
        content += rawContent.mid(lastPos, match.capturedStart() - lastPos);

        QString emoteId = match.captured(1);
        QString emoteName = match.captured(2);

        // Track emote position in the cleaned content
        NativeEmotePosition ep;
        ep.emoteId = emoteId;
        ep.startPos = content.length();
        ep.endPos = content.length() + emoteName.length() - 1;
        nativeEmotes.append(ep);

        // Add emote name to content
        content += emoteName;
        lastPos = match.capturedEnd();
    }
    // Add remaining text
    content += rawContent.mid(lastPos);

    QJsonObject sender = data["sender"].toObject();
    QString odDd = QString::number(sender["id"].toInt());
    QString username = sender["username"].toString();
    QString slug = sender["slug"].toString();

    ChatUser user(odDd, slug, username, PlatformType::Kick);

    // Parse identity (badges and color)
    QJsonObject identity = sender["identity"].toObject();
    QString colorStr = identity["color"].toString();
    if (!colorStr.isEmpty()) {
        user.setColor(QColor(colorStr));
    }

    // Parse badges with image URLs
    QList<UserBadge> badges;
    QJsonArray badgeArray = identity["badges"].toArray();
    for (const QJsonValue& val : badgeArray) {
        QJsonObject badgeObj = val.toObject();
        UserBadge badge;
        badge.id = badgeObj["type"].toString();
        badge.name = badgeObj["text"].toString();

        // Debug badge data - print full badge object
        qCDebug(lcKick) << "[Kick] Badge type:" << badge.id << "text:" << badge.name
                 << "count:" << badgeObj["count"].toInt()
                 << "full:" << QJsonDocument(badgeObj).toJson(QJsonDocument::Compact);

        // Set badge image URL based on badge type and count
        int count = badgeObj["count"].toInt();
        badge.imageUrl = getBadgeImageUrl(badge.id, count);
        qCDebug(lcKick) << "[Kick] Badge URL:" << badge.imageUrl.toString();

        badges.append(badge);

        // Set status flags
        if (badge.id == "moderator") {
            user.setModerator(true);
        } else if (badge.id == "subscriber") {
            user.setSubscriber(true);
        } else if (badge.id == "vip") {
            user.setVip(true);
        } else if (badge.id == "broadcaster") {
            user.setBroadcaster(true);
        }
    }
    user.setBadges(badges);

    ChatMessage msg(messageId, m_channelId, user, content, PlatformType::Kick);

    // Parse timestamp
    QString createdAt = data["created_at"].toString();
    if (!createdAt.isEmpty()) {
        msg.setTimestamp(QDateTime::fromString(createdAt, Qt::ISODate));
    }

    // Set emotes parsed from inline [emote:ID:NAME] format
    msg.setNativeEmotes(nativeEmotes);

    emit messageReceived(msg);
}

QUrl KickChatProvider::getBadgeImageUrl(const QString& badgeType, int count)
{
    QString type = badgeType.toLower();

    // For subscriber badges, use channel-specific badge images based on months
    if (type == "subscriber" && !m_subscriberBadges.isEmpty()) {
        // Find the highest tier that matches the subscriber months
        // Tiers are typically: 1, 2, 3, 6, 9, 12 months
        QString badgeUrl;
        for (auto it = m_subscriberBadges.constBegin(); it != m_subscriberBadges.constEnd(); ++it) {
            if (count >= it.key()) {
                badgeUrl = it.value();
            }
        }
        if (!badgeUrl.isEmpty()) {
            return QUrl(badgeUrl);
        }
    }

    // Official Kick badges are inline SVGs - we embed them as data URIs
    // Badge SVGs are defined in kick_badge_svgs.h
    QString svg;
    if (type == "vip") {
        svg = KickBadges::VIP_SVG;
    } else if (type == "founder") {
        svg = KickBadges::FOUNDER_SVG;
    } else if (type == "og") {
        svg = KickBadges::OG_SVG;
    } else if (type == "moderator") {
        svg = KickBadges::MODERATOR_SVG;
    } else if (type == "broadcaster") {
        svg = KickBadges::BROADCASTER_SVG;
    } else if (type == "verified") {
        svg = KickBadges::VERIFIED_SVG;
    } else if (type == "staff") {
        svg = KickBadges::STAFF_SVG;
    } else if (type == "sub_gifter" || type == "subgifter") {
        // Select tiered gift badge based on count
        if (count >= 500) {
            svg = KickBadges::SUB_GIFTER_500_SVG;
        } else if (count >= 450) {
            svg = KickBadges::SUB_GIFTER_450_SVG;
        } else if (count >= 400) {
            svg = KickBadges::SUB_GIFTER_400_SVG;
        } else if (count >= 350) {
            svg = KickBadges::SUB_GIFTER_350_SVG;
        } else if (count >= 300) {
            svg = KickBadges::SUB_GIFTER_300_SVG;
        } else if (count >= 250) {
            svg = KickBadges::SUB_GIFTER_250_SVG;
        } else if (count >= 200) {
            svg = KickBadges::SUB_GIFTER_200_SVG;
        } else if (count >= 150) {
            svg = KickBadges::SUB_GIFTER_150_SVG;
        } else if (count >= 100) {
            svg = KickBadges::SUB_GIFTER_100_SVG;
        } else if (count >= 50) {
            svg = KickBadges::SUB_GIFTER_50_SVG;
        } else if (count >= 25) {
            svg = KickBadges::SUB_GIFTER_25_SVG;
        } else if (count >= 10) {
            svg = KickBadges::SUB_GIFTER_10_SVG;
        } else if (count >= 5) {
            svg = KickBadges::SUB_GIFTER_5_SVG;
        } else {
            svg = KickBadges::SUB_GIFTER_1_SVG;
        }
    } else if (type == "subscriber") {
        // Default subscriber badge when channel has no custom badges
        svg = KickBadges::SUBSCRIBER_SVG;
    } else if (type == "sidekick") {
        svg = KickBadges::SIDEKICK_SVG;
    } else if (type == "trainwreckstv") {
        svg = KickBadges::TRAINWRECKSTV_SVG;
    }

    if (!svg.isEmpty()) {
        // Return as data URI
        QByteArray svgData = svg.toUtf8();
        return QUrl("data:image/svg+xml;base64," + svgData.toBase64());
    }

    return QUrl();
}
