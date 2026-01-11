#include "message_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

MessageDao::MessageDao(QObject* parent)
    : QObject(parent)
{
}

QList<ChatMessage> MessageDao::getMessagesForChannel(int channelDbId, int limit, int offset)
{
    QList<ChatMessage> messages;
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT message_id, user_id, username, display_name, content, message_type, "
                  "timestamp, is_deleted FROM messages WHERE channel_id = ? "
                  "ORDER BY timestamp DESC LIMIT ? OFFSET ?");
    query.addBindValue(channelDbId);
    query.addBindValue(limit);
    query.addBindValue(offset);
    query.exec();

    while (query.next()) {
        ChatUser user(
            query.value(1).toString(),
            query.value(2).toString(),
            query.value(3).toString(),
            PlatformType::Twitch // Will be overridden by channel context
        );

        ChatMessage msg(
            query.value(0).toString(),
            QString::number(channelDbId),
            user,
            query.value(4).toString(),
            PlatformType::Twitch
        );

        QString typeStr = query.value(5).toString();
        if (typeStr == "action") {
            msg.setMessageType(MessageType::Action);
        } else if (typeStr == "system") {
            msg.setMessageType(MessageType::System);
        }

        msg.setTimestamp(QDateTime::fromSecsSinceEpoch(query.value(6).toLongLong()));
        msg.setDeleted(query.value(7).toBool());

        messages.prepend(msg); // Reverse order since we queried DESC
    }

    return messages;
}

QList<ChatMessage> MessageDao::searchMessages(int channelDbId, const QString& searchQuery, int limit)
{
    QList<ChatMessage> messages;
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT message_id, user_id, username, display_name, content, message_type, "
                  "timestamp, is_deleted FROM messages WHERE channel_id = ? "
                  "AND content LIKE ? ORDER BY timestamp DESC LIMIT ?");
    query.addBindValue(channelDbId);
    query.addBindValue("%" + searchQuery + "%");
    query.addBindValue(limit);
    query.exec();

    while (query.next()) {
        ChatUser user(
            query.value(1).toString(),
            query.value(2).toString(),
            query.value(3).toString(),
            PlatformType::Twitch
        );

        ChatMessage msg(
            query.value(0).toString(),
            QString::number(channelDbId),
            user,
            query.value(4).toString(),
            PlatformType::Twitch
        );

        msg.setTimestamp(QDateTime::fromSecsSinceEpoch(query.value(6).toLongLong()));
        msg.setDeleted(query.value(7).toBool());

        messages.prepend(msg);
    }

    return messages;
}

bool MessageDao::insertMessage(int channelDbId, const ChatMessage& message)
{
    QSqlQuery query(Database::instance()->db());

    QString messageTypeStr = "chat";
    switch (message.messageType()) {
        case MessageType::Action: messageTypeStr = "action"; break;
        case MessageType::System: messageTypeStr = "system"; break;
        case MessageType::Subscription: messageTypeStr = "subscription"; break;
        case MessageType::Raid: messageTypeStr = "raid"; break;
        case MessageType::Announcement: messageTypeStr = "announcement"; break;
        default: break;
    }

    query.prepare("INSERT INTO messages (message_id, channel_id, user_id, username, display_name, "
                  "content, message_type, timestamp, is_deleted) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(message.id());
    query.addBindValue(channelDbId);
    query.addBindValue(message.user().id());
    query.addBindValue(message.user().username());
    query.addBindValue(message.user().displayName());
    query.addBindValue(message.rawContent());
    query.addBindValue(messageTypeStr);
    query.addBindValue(message.timestamp().toSecsSinceEpoch());
    query.addBindValue(message.isDeleted() ? 1 : 0);

    if (!query.exec()) {
        qWarning() << "Failed to insert message:" << query.lastError().text();
        return false;
    }

    return true;
}

bool MessageDao::markMessageDeleted(const QString& messageId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE messages SET is_deleted = 1 WHERE message_id = ?");
    query.addBindValue(messageId);

    if (!query.exec()) {
        qWarning() << "Failed to mark message deleted:" << query.lastError().text();
        return false;
    }

    return true;
}

bool MessageDao::deleteMessagesForChannel(int channelDbId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM messages WHERE channel_id = ?");
    query.addBindValue(channelDbId);

    if (!query.exec()) {
        qWarning() << "Failed to delete messages:" << query.lastError().text();
        return false;
    }

    return true;
}

int MessageDao::getMessageCount(int channelDbId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT COUNT(*) FROM messages WHERE channel_id = ?");
    query.addBindValue(channelDbId);
    query.exec();

    if (query.next()) {
        return query.value(0).toInt();
    }

    return 0;
}
