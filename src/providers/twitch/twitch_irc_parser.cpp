#include "twitch_chat_provider.h"
#include "twitch_message.h"
#include "core/logging.h"
#include <QUuid>

void TwitchChatProvider::parseIrcMessage(const QString& rawMessage)
{
    const auto line = TwitchMessage::parseLine(rawMessage);
    if (!line) return;
    const auto& tags = line->tags;
    const QString& message = line->message;
    const QString& command = line->command;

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
        emit messageReceived(TwitchMessage::parseChatMessage(*line, m_channelId, m_channelName));
    }
    else if (command == "CLEARCHAT") {
        handleClearChat(tags, message);
    }
    else if (command == "CLEARMSG") {
        handleClearMsg(tags);
    }
    else if (command == "USERNOTICE") {
        handleUserNotice(tags, line->text());
    }
    else if (command == "ROOMSTATE") {
        handleRoomState(tags);
    }
    else if (command == "USERSTATE" || command == "GLOBALUSERSTATE") {
        // USERSTATE is sent after joining a channel and after sending a message
        // It contains our badges and color for this channel
        ChatUser selfUser = TwitchMessage::parseUser(tags, m_channelName);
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
        ChatUser systemUser("system", "system", "System", PlatformType::Twitch);
        ChatMessage sysMsg(
            QUuid::createUuid().toString(),
            m_channelId,
            systemUser,
            line->text(),
            PlatformType::Twitch
        );
        sysMsg.setMessageType(MessageType::System);
        emit messageReceived(sysMsg);
    }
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

    if (msgId == "sub" || msgId == "resub") {
        int months = tags.value("msg-param-cumulative-months", "1").toInt();
        QString subPlan = tags.value("msg-param-sub-plan", "1000");
        int tier = subPlan == "Prime" ? 1 : (subPlan.toInt() / 1000);

        auto event = QSharedPointer<SubscriptionEvent>::create(
            m_channelId, PlatformType::Twitch,
            userId, login, tier, months, message
        );
        emit eventReceived(event);
        emit messageReceived(userNoticeMessage(tags));
    }
    else if (msgId == "raid") {
        int viewerCount = tags.value("msg-param-viewerCount", "0").toInt();
        QString raiderName = tags.value("msg-param-displayName", login);

        auto event = QSharedPointer<RaidEvent>::create(
            m_channelId, PlatformType::Twitch,
            userId, raiderName, viewerCount
        );
        emit eventReceived(event);
        emit messageReceived(userNoticeMessage(tags));
    }
}

ChatMessage TwitchChatProvider::userNoticeMessage(const QHash<QString, QString>& tags) const
{
    const QString noticeType = tags.value("msg-id");
    const bool isRaid = noticeType == "raid";
    if (!isRaid && noticeType != "sub" && noticeType != "resub") return {};

    ChatMessage message(tags.value("id", QUuid::createUuid().toString()), m_channelId,
                        ChatUser("system", "system", "System", PlatformType::Twitch),
                        tags.value("system-msg"), PlatformType::Twitch);
    message.setMessageType(isRaid ? MessageType::Raid : MessageType::Subscription);
    if (const qint64 sentAt = tags.value("tmi-sent-ts").toLongLong(); sentAt > 0) {
        message.setTimestamp(QDateTime::fromMSecsSinceEpoch(sentAt));
    }
    return message;
}

QList<ChatMessage> TwitchChatProvider::parseRawLog(const QStringList& lines)
{
    QList<ChatMessage> messages;
    for (const QString& rawLine : lines) {
        const auto line = TwitchMessage::parseLine(rawLine);
        if (!line) continue;
        if (line->command == "PRIVMSG") {
            messages.append(TwitchMessage::parseChatMessage(*line, m_channelId, m_channelName));
        } else if (line->command == "USERNOTICE") {
            const ChatMessage notice = userNoticeMessage(line->tags);
            if (notice.isValid()) messages.append(notice);
        } else if (line->command == "CLEARMSG") {
            markDeleted(messages, line->tags.value("target-msg-id"));
        } else if (line->command == "CLEARCHAT" && !line->tags.contains("target-user-id")) {
            messages.clear();
        }
    }
    return messages;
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
