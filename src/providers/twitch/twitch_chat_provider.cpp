#include "twitch_chat_provider.h"
#include "core/logging.h"
#include "services/badge_cache.h"
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QUuid>
#include <QProcessEnvironment>

// Initialize IRC_URL with environment variable support for test mode
const QString TwitchChatProvider::IRC_URL = []() {
#ifdef ENABLE_TEST_MODE
    QString envUrl = QProcessEnvironment::systemEnvironment().value("STREAMCHAT_TWITCH_IRC_URL");
    if (!envUrl.isEmpty()) {
        return envUrl;
    }
#endif
    return QString("wss://irc-ws.chat.twitch.tv:443");
}();

TwitchChatProvider::TwitchChatProvider(QObject* parent)
    : ChatProvider(parent)
    , m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
    , m_api(new TwitchApi(this))
    , m_pingTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
{
    QObject::connect(m_webSocket, &QWebSocket::connected, this, &TwitchChatProvider::onConnected);
    QObject::connect(m_webSocket, &QWebSocket::disconnected, this, &TwitchChatProvider::onDisconnected);
    QObject::connect(m_webSocket, &QWebSocket::textMessageReceived, this, &TwitchChatProvider::onTextMessageReceived);
    QObject::connect(m_webSocket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this, &TwitchChatProvider::onError);

    m_pingTimer->setInterval(60000); // Ping every 60 seconds
    QObject::connect(m_pingTimer, &QTimer::timeout, this, &TwitchChatProvider::onPingTimer);

    m_reconnectTimer->setSingleShot(true);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, &TwitchChatProvider::reconnectToChannel);

    // API signals for channel info
    QObject::connect(m_api, &TwitchApi::usersReceived, this, &TwitchChatProvider::onUsersReceived);
    QObject::connect(m_api, &TwitchApi::streamsReceived, this, &TwitchChatProvider::onStreamsReceived);
}

TwitchChatProvider::~TwitchChatProvider()
{
    disconnectFromChannel();
}

void TwitchChatProvider::setClientId(const QString& clientId)
{
    m_clientId = clientId;
    m_api->setClientId(clientId);
}

void TwitchChatProvider::setAuthState(AuthStatePtr authState)
{
    m_authState = authState;
    if (auto auth = std::dynamic_pointer_cast<AuthenticatedAuthState>(authState)) {
        m_api->setAccessToken(auth->accessToken());
    }
}

void TwitchChatProvider::connectToChannel(const QString& channelId, const QString& channelName)
{
    qCDebug(lcTwitch) << "[Twitch] connectToChannel called - channelId:" << channelId << "channelName:" << channelName;

    if (m_connectionState == ConnectionState::Connected ||
        m_connectionState == ConnectionState::Connecting) {
        qCDebug(lcTwitch) << "[Twitch] Already connected/connecting, disconnecting first";
        disconnectFromChannel();
    }

    m_channelId = channelId;
    m_channelName = channelName.toLower();
    m_reconnectAttempts = 0;

    setConnectionState(ConnectionState::Connecting);
    qCDebug(lcTwitch) << "[Twitch] Opening WebSocket connection to" << IRC_URL;
    m_webSocket->open(QUrl(IRC_URL));

    // Load badges from proxy cache
    BadgeCache::instance()->loadGlobalBadges();
    BadgeCache::instance()->loadChannelBadges(channelName);

    // Fetch channel info (profile pic, live status)
    m_profileImageUrl = QUrl();
    m_pendingStreamFetch = true;
    m_api->getUsers({channelName});
}

void TwitchChatProvider::disconnectFromChannel()
{
    m_pingTimer->stop();
    m_reconnectTimer->stop();

    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->close();
    }

    setConnectionState(ConnectionState::Disconnected);
}

void TwitchChatProvider::reconnectToChannel()
{
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        qCDebug(lcTwitch) << "[Twitch] Max reconnect attempts reached, giving up";
        setConnectionState(ConnectionState::Error);
        emit errorOccurred("Maximum reconnection attempts reached");
        return;
    }

    m_reconnectAttempts++;
    setConnectionState(ConnectionState::Reconnecting);

    // Close existing connection
    m_pingTimer->stop();
    m_reconnectTimer->stop();
    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->close();
    }

    // Reopen websocket after exponential backoff
    int delay = qMin(1000 * (1 << m_reconnectAttempts), 30000);
    qCDebug(lcTwitch) << "[Twitch] Reconnecting in" << delay << "ms (attempt"
                      << m_reconnectAttempts << "/" << MAX_RECONNECT_ATTEMPTS << ")";
    QTimer::singleShot(delay, this, [this]() {
        if (m_connectionState == ConnectionState::Reconnecting) {
            m_webSocket->open(QUrl(IRC_URL));
        }
    });
}

void TwitchChatProvider::sendMessage(const QString& message)
{
    if (m_connectionState != ConnectionState::Connected) {
        return;
    }

    QString cmd = QString("PRIVMSG #%1 :%2").arg(m_channelName, message);
    m_webSocket->sendTextMessage(cmd);
}

void TwitchChatProvider::sendReply(const QString& message, const QString& replyToId)
{
    if (m_connectionState != ConnectionState::Connected) {
        return;
    }

    QString cmd = QString("@reply-parent-msg-id=%1 PRIVMSG #%2 :%3")
        .arg(replyToId, m_channelName, message);
    m_webSocket->sendTextMessage(cmd);
}

void TwitchChatProvider::setConnectionState(ConnectionState state)
{
    if (m_connectionState != state) {
        qCDebug(lcTwitch) << "[Twitch] Connection state:" << static_cast<int>(m_connectionState) << "->" << static_cast<int>(state);
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

void TwitchChatProvider::onConnected()
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket connected, authenticating...";
    authenticate();
}

void TwitchChatProvider::authenticate()
{
    // Request capabilities
    qCDebug(lcTwitch) << "[Twitch] Requesting IRC capabilities";
    m_webSocket->sendTextMessage("CAP REQ :twitch.tv/membership twitch.tv/tags twitch.tv/commands");

    // Authenticate
    QString token = "SCHMOOPIIE"; // Anonymous token
    QString nick = "justinfan" + QString::number(QRandomGenerator::global()->bounded(10000, 99999));

    if (m_authState && m_authState->isAuthenticated()) {
        auto auth = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authState);
        if (auth) {
            token = "oauth:" + auth->accessToken();
            nick = auth->username();
            qCDebug(lcTwitch) << "[Twitch] Authenticating as" << nick;
        }
    } else {
        qCDebug(lcTwitch) << "[Twitch] Authenticating anonymously as" << nick;
    }

    m_webSocket->sendTextMessage("PASS " + token);
    m_webSocket->sendTextMessage("NICK " + nick);

    joinChannel();
}

void TwitchChatProvider::joinChannel()
{
    if (!m_channelName.isEmpty()) {
        qCDebug(lcTwitch) << "[Twitch] Joining channel #" << m_channelName;
        m_webSocket->sendTextMessage("JOIN #" + m_channelName);
    } else {
        qCDebug(lcTwitch) << "[Twitch] No channel name set, skipping JOIN";
    }
}

void TwitchChatProvider::onDisconnected()
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket disconnected";
    m_pingTimer->stop();

    if (m_connectionState != ConnectionState::Disconnected) {
        qCDebug(lcTwitch) << "[Twitch] Unexpected disconnect, attempting reconnect";
        reconnectToChannel();
    }
}

void TwitchChatProvider::onError(QAbstractSocket::SocketError error)
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket error:" << error << m_webSocket->errorString();
    emit errorOccurred(m_webSocket->errorString());
}

void TwitchChatProvider::onPingTimer()
{
    m_webSocket->sendTextMessage("PING :tmi.twitch.tv");
}

void TwitchChatProvider::onTextMessageReceived(const QString& message)
{
    QStringList lines = message.split("\r\n", Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        emit rawMessageReceived(line);
        parseIrcMessage(line);
    }
}

void TwitchChatProvider::parseIrcMessage(const QString& rawMessage)
{
    // Parse IRC tags
    QHash<QString, QString> tags;
    QString message = rawMessage;

    if (message.startsWith('@')) {
        int spaceIndex = message.indexOf(' ');
        QString tagString = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);

        QStringList tagPairs = tagString.split(';');
        for (const QString& pair : tagPairs) {
            int eqIndex = pair.indexOf('=');
            if (eqIndex > 0) {
                QString key = pair.left(eqIndex);
                QString value = pair.mid(eqIndex + 1);
                // Unescape IRC tag values
                value.replace("\\s", " ");
                value.replace("\\n", "\n");
                value.replace("\\r", "\r");
                value.replace("\\:", ";");
                value.replace("\\\\", "\\");
                tags.insert(key, value);
            }
        }
    }

    // Parse IRC prefix and command
    QString prefix;
    if (message.startsWith(':')) {
        int spaceIndex = message.indexOf(' ');
        prefix = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);
    }

    QStringList parts = message.split(' ');
    if (parts.isEmpty()) return;

    QString command = parts[0];

    // Handle different IRC commands
    if (command == "PING") {
        m_webSocket->sendTextMessage("PONG :tmi.twitch.tv");
    }
    else if (command == "PONG") {
        // Ignore pong responses
    }
    else if (command == "PRIVMSG") {
        // Chat message
        int colonIndex = message.indexOf(':', 1);
        QString msgContent = colonIndex > 0 ? message.mid(colonIndex + 1) : "";
        ChatMessage chatMsg = parsePrivMsg(msgContent, tags);
        emit messageReceived(chatMsg);
    }
    else if (command == "CLEARCHAT") {
        handleClearChat(tags, message);
    }
    else if (command == "CLEARMSG") {
        handleClearMsg(tags);
    }
    else if (command == "USERNOTICE") {
        int colonIndex = message.indexOf(':', 1);
        QString msgContent = colonIndex > 0 ? message.mid(colonIndex + 1) : "";
        handleUserNotice(tags, msgContent);
    }
    else if (command == "ROOMSTATE") {
        handleRoomState(tags);
    }
    else if (command == "USERSTATE" || command == "GLOBALUSERSTATE") {
        // USERSTATE is sent after joining a channel and after sending a message
        // It contains our badges and color for this channel
        ChatUser selfUser = parseUser(tags);
        emit selfUserUpdated(selfUser);
    }
    else if (command == "001" || command == "376") {
        // Successfully connected
        qCDebug(lcTwitch) << "[Twitch] IRC connection established (command:" << command << ")";
        setConnectionState(ConnectionState::Connected);
        m_reconnectAttempts = 0;
        m_pingTimer->start();
    }
    else if (command == "NOTICE") {
        // System notice
        int colonIndex = message.indexOf(':', 1);
        QString noticeMsg = colonIndex > 0 ? message.mid(colonIndex + 1) : "";

        ChatUser systemUser("system", "system", "System", PlatformType::Twitch);
        ChatMessage sysMsg(
            QUuid::createUuid().toString(),
            m_channelId,
            systemUser,
            noticeMsg,
            PlatformType::Twitch
        );
        sysMsg.setMessageType(MessageType::System);
        emit messageReceived(sysMsg);
    }
}

ChatMessage TwitchChatProvider::parsePrivMsg(const QString& raw, const QHash<QString, QString>& tags)
{
    QString messageId = tags.value("id", QUuid::createUuid().toString());
    ChatUser user = parseUser(tags);

    ChatMessage msg(messageId, m_channelId, user, raw, PlatformType::Twitch);

    // Set timestamp
    QString tmiSent = tags.value("tmi-sent-ts");
    if (!tmiSent.isEmpty()) {
        msg.setTimestamp(QDateTime::fromMSecsSinceEpoch(tmiSent.toLongLong()));
    }

    // Check for action message (/me) — strip \x01ACTION ...\x01 wrapper
    bool isAction = raw.startsWith("\x01" "ACTION ") && raw.endsWith("\x01");
    if (isAction) {
        msg.setMessageType(MessageType::Action);
        QString stripped = raw.mid(8, raw.length() - 9);  // remove "\x01" "ACTION " prefix and "\x01" suffix
        msg.setRawContent(stripped);
    }

    // Check for first message
    if (tags.value("first-msg") == "1") {
        msg.setFirstMessage(true);
    }

    // Check for highlighted message
    if (tags.value("msg-id") == "highlighted-message") {
        msg.setHighlighted(true);
    }

    // Handle reply
    QString replyTo = tags.value("reply-parent-msg-id");
    QString replyUser = tags.value("reply-parent-user-login");
    if (!replyTo.isEmpty()) {
        msg.setReplyTo(replyTo, replyUser);
    }

    // Parse Twitch native emotes from the emotes tag
    QString emotesTag = tags.value("emotes");
    if (!emotesTag.isEmpty()) {
        QList<NativeEmotePosition> nativeEmotes;
        // Emote positions reference the original raw text. For ACTION messages,
        // we stripped the 8-char "\x01" "ACTION " prefix, so shift positions back.
        int offset = isAction ? 8 : 0;
        // Format: emote_id:start-end,start-end/emote_id:start-end
        QStringList emoteParts = emotesTag.split('/');
        for (const QString& part : emoteParts) {
            int colonIdx = part.indexOf(':');
            if (colonIdx > 0) {
                QString emoteId = part.left(colonIdx);
                QString positions = part.mid(colonIdx + 1);
                QStringList posList = positions.split(',');
                for (const QString& pos : posList) {
                    QStringList range = pos.split('-');
                    if (range.size() == 2) {
                        NativeEmotePosition ep;
                        ep.emoteId = emoteId;
                        ep.startPos = range[0].toInt() - offset;
                        ep.endPos = range[1].toInt() - offset;
                        nativeEmotes.append(ep);
                    }
                }
            }
        }
        msg.setNativeEmotes(nativeEmotes);
    }

    return msg;
}

ChatUser TwitchChatProvider::parseUser(const QHash<QString, QString>& tags)
{
    QString userId = tags.value("user-id");
    QString login = tags.value("login", tags.value("display-name").toLower());
    QString displayName = tags.value("display-name", login);

    ChatUser user(userId, login, displayName, PlatformType::Twitch);

    // Parse color
    user.setColor(parseColor(tags.value("color")));

    // Parse badges
    user.setBadges(parseBadges(tags.value("badges")));

    // Set status flags based on badges
    for (const UserBadge& badge : user.badges()) {
        if (badge.id.startsWith("moderator/")) {
            user.setModerator(true);
        } else if (badge.id.startsWith("subscriber/")) {
            user.setSubscriber(true);
        } else if (badge.id.startsWith("vip/")) {
            user.setVip(true);
        } else if (badge.id.startsWith("broadcaster/")) {
            user.setBroadcaster(true);
        }
    }

    return user;
}

QList<UserBadge> TwitchChatProvider::parseBadges(const QString& badgeString)
{
    QList<UserBadge> badges;
    if (badgeString.isEmpty()) return badges;

    BadgeCache* badgeCache = BadgeCache::instance();

    QStringList badgeParts = badgeString.split(',');
    for (const QString& part : badgeParts) {
        // Badge format: name/version
        UserBadge badge;
        badge.id = part;

        // Extract name from badge id (e.g., "subscriber/12" -> "subscriber")
        int slashIndex = part.indexOf('/');
        badge.name = slashIndex > 0 ? part.left(slashIndex) : part;

        // Get URL from badge cache (checks channel first, then global)
        QUrl badgeUrl = badgeCache->getBadgeUrl(part, m_channelName);
        badge.imageUrl = badgeUrl;

        badges.append(badge);
    }

    return badges;
}

QColor TwitchChatProvider::parseColor(const QString& colorStr)
{
    if (colorStr.isEmpty()) {
        // Return default Twitch colors
        static const QStringList defaultColors = {
            "#FF0000", "#0000FF", "#008000", "#B22222", "#FF7F50",
            "#9ACD32", "#FF4500", "#2E8B57", "#DAA520", "#D2691E",
            "#5F9EA0", "#1E90FF", "#FF69B4", "#8A2BE2", "#00FF7F"
        };
        return QColor(defaultColors[QRandomGenerator::global()->bounded(defaultColors.size())]);
    }
    return QColor(colorStr);
}

void TwitchChatProvider::handleClearChat(const QHash<QString, QString>& tags, const QString& message)
{
    QString targetUserId = tags.value("target-user-id");

    if (targetUserId.isEmpty()) {
        // Chat cleared
        auto event = QSharedPointer<ChatClearedEvent>::create(m_channelId, PlatformType::Twitch);
        emit eventReceived(event);
    } else {
        // User timeout/ban
        int duration = tags.value("ban-duration", "-1").toInt();
        int colonIndex = message.indexOf(':', message.indexOf('#') + 1);
        QString username = colonIndex > 0 ? message.mid(colonIndex + 1).trimmed() : "";

        if (duration > 0) {
            // Timeout
            auto event = QSharedPointer<TimeoutEvent>::create(
                m_channelId, PlatformType::Twitch,
                targetUserId, username, duration
            );
            emit eventReceived(event);
        } else {
            // Ban
            auto event = QSharedPointer<BanEvent>::create(
                m_channelId, PlatformType::Twitch,
                targetUserId, username
            );
            emit eventReceived(event);
        }
    }
}

void TwitchChatProvider::handleClearMsg(const QHash<QString, QString>& tags)
{
    QString messageId = tags.value("target-msg-id");
    QString userId = tags.value("login"); // This is actually the user who sent the deleted message

    auto event = QSharedPointer<MessageDeletedEvent>::create(
        m_channelId, PlatformType::Twitch, messageId, userId
    );
    emit eventReceived(event);
}

void TwitchChatProvider::handleUserNotice(const QHash<QString, QString>& tags, const QString& message)
{
    QString msgId = tags.value("msg-id");
    QString userId = tags.value("user-id");
    QString login = tags.value("login");
    QString systemMsg = tags.value("system-msg");

    if (msgId == "sub" || msgId == "resub") {
        int months = tags.value("msg-param-cumulative-months", "1").toInt();
        QString subPlan = tags.value("msg-param-sub-plan", "1000");
        int tier = subPlan == "Prime" ? 1 : (subPlan.toInt() / 1000);

        auto event = QSharedPointer<SubscriptionEvent>::create(
            m_channelId, PlatformType::Twitch,
            userId, login, tier, months, message
        );
        emit eventReceived(event);

        // Also emit as a system message
        ChatUser sysUser("system", "system", "System", PlatformType::Twitch);
        ChatMessage sysMsg(
            QUuid::createUuid().toString(),
            m_channelId,
            sysUser,
            systemMsg,
            PlatformType::Twitch
        );
        sysMsg.setMessageType(MessageType::Subscription);
        emit messageReceived(sysMsg);
    }
    else if (msgId == "raid") {
        int viewerCount = tags.value("msg-param-viewerCount", "0").toInt();
        QString raiderName = tags.value("msg-param-displayName", login);

        auto event = QSharedPointer<RaidEvent>::create(
            m_channelId, PlatformType::Twitch,
            userId, raiderName, viewerCount
        );
        emit eventReceived(event);

        // System message for raid
        ChatUser sysUser("system", "system", "System", PlatformType::Twitch);
        ChatMessage sysMsg(
            QUuid::createUuid().toString(),
            m_channelId,
            sysUser,
            systemMsg,
            PlatformType::Twitch
        );
        sysMsg.setMessageType(MessageType::Raid);
        emit messageReceived(sysMsg);
    }
}

void TwitchChatProvider::handleRoomState(const QHash<QString, QString>& tags)
{
    // Room state contains room-id which is the numeric channel ID
    QString roomId = tags.value("room-id");
    if (!roomId.isEmpty() && roomId != m_channelId) {
        qCDebug(lcTwitch) << "[Twitch] ROOMSTATE room-id:" << roomId << "(was:" << m_channelId << ")";
        m_channelId = roomId;
        emit channelIdResolved(roomId);
    }
}

void TwitchChatProvider::onUsersReceived(const QJsonArray& users)
{
    if (users.isEmpty()) {
        qCDebug(lcTwitch) << "[Twitch] No user info received for" << m_channelName;
        return;
    }

    QJsonObject user = users[0].toObject();
    QString login = user["login"].toString().toLower();

    // Make sure this is for our channel
    if (login != m_channelName) {
        return;
    }

    m_profileImageUrl = QUrl(user["profile_image_url"].toString());
    QString broadcasterId = user["id"].toString();

    qCDebug(lcTwitch) << "[Twitch] Profile pic for" << m_channelName << ":" << m_profileImageUrl.toString().left(60);

    // Now fetch stream status
    if (m_pendingStreamFetch && !broadcasterId.isEmpty()) {
        m_api->getStreams({broadcasterId});
    }
}

void TwitchChatProvider::onStreamsReceived(const QJsonArray& streams)
{
    if (!m_pendingStreamFetch) {
        return;
    }
    m_pendingStreamFetch = false;

    bool isLive = false;
    int viewerCount = 0;

    // Check if our channel is in the streams array
    for (const QJsonValue& val : streams) {
        QJsonObject stream = val.toObject();
        QString login = stream["user_login"].toString().toLower();
        if (login == m_channelName) {
            isLive = true;
            viewerCount = stream["viewer_count"].toInt();
            break;
        }
    }

    qCDebug(lcTwitch) << "[Twitch] Channel" << m_channelName << "is live:" << isLive << "viewers:" << viewerCount;

    // Emit the channel info signal
    emit channelInfoUpdated(m_profileImageUrl, isLive, viewerCount);
}
