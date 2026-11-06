#include "twitch_chat_provider.h"
#include "services/badge_cache.h"
#include "core/logging.h"
#include <QUuid>
#include <QRandomGenerator>
#include <QRegularExpression>

void TwitchChatProvider::parseIrcMessage(const QString& rawMessage)
{
    // Parse IRC tags
    QHash<QString, QString> tags;
    QString message = rawMessage;

    if (message.startsWith('@')) {
        int spaceIndex = message.indexOf(' ');
        if (spaceIndex < 0) return;
        QString tagString = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);

        QStringList tagPairs = tagString.split(';');
        for (const QString& pair : tagPairs) {
            int eqIndex = pair.indexOf('=');
            if (eqIndex > 0) {
                QString key = pair.left(eqIndex);
                QString value = pair.mid(eqIndex + 1);
                QString decoded;
                for (qsizetype i = 0; i < value.size(); ++i) {
                    if (value[i] != '\\') {
                        decoded.append(value[i]);
                        continue;
                    }
                    if (++i == value.size()) break;
                    switch (value[i].unicode()) {
                    case 's': decoded.append(' '); break;
                    case 'n': decoded.append('\n'); break;
                    case 'r': decoded.append('\r'); break;
                    case ':': decoded.append(';'); break;
                    default: decoded.append(value[i]); break;
                    }
                }
                value = decoded;
                tags.insert(key, value);
            }
        }
    }

    // Parse IRC prefix and command
    QString prefix;
    if (message.startsWith(':')) {
        int spaceIndex = message.indexOf(' ');
        if (spaceIndex < 0) return;
        prefix = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);
    }

    QStringList parts = message.split(' ');
    if (parts.isEmpty()) return;

    QString command = parts[0];

    // Handle different IRC commands
    if (command == "PING") {
        m_webSocket->sendTextMessage("PONG" + message.mid(4));
    }
    else if (command == "RECONNECT") {
        reconnectToChannel();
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
