#include "message_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <algorithm>

MessageDao::MessageDao(QObject* parent)
    : QObject(parent)
{
}

namespace {
// What is needed to show a message the way it arrived, stored in raw_data
QByteArray appearanceToJson(const ChatMessage& message)
{
    QJsonArray badges;
    for (const auto& badge : message.user().badges())
        badges.append(QJsonObject{{"id", badge.id}, {"name", badge.name}, {"url", badge.imageUrl.toString()}});
    QJsonArray emotes;
    for (const auto& emote : message.nativeEmotes())
        emotes.append(QJsonObject{{"id", emote.emoteId}, {"start", emote.startPos}, {"end", emote.endPos}});
    return QJsonDocument(QJsonObject{{"color", message.user().color().name()},
                                     {"badges", badges}, {"emotes", emotes}}).toJson(QJsonDocument::Compact);
}

void restoreAppearance(const QByteArray& json, ChatUser& user, QList<NativeEmotePosition>& emotes)
{
    const auto object = QJsonDocument::fromJson(json).object();
    const QColor color(object["color"].toString());
    if (color.isValid()) user.setColor(color);
    for (const auto& entry : object["badges"].toArray()) {
        const auto value = entry.toObject();
        UserBadge badge;
        badge.id = value["id"].toString();
        badge.name = value["name"].toString();
        badge.imageUrl = QUrl(value["url"].toString());
        user.addBadge(badge);
    }
    for (const auto& entry : object["emotes"].toArray()) {
        const auto value = entry.toObject();
        NativeEmotePosition emote;
        emote.emoteId = value["id"].toString();
        emote.startPos = value["start"].toInt();
        emote.endPos = value["end"].toInt();
        emotes.append(emote);
    }
}

QList<ChatMessage> readMessages(QSqlQuery& query)
{
    QList<ChatMessage> messages;
    if (!query.exec()) {
        qWarning() << "Failed to read messages:" << query.lastError().text();
        return messages;
    }
    while (query.next()) {
        const auto platform = platformTypeFromString(query.value(8).toString());
        ChatUser user(query.value(1).toString(), query.value(2).toString(),
                      query.value(3).toString(), platform);
        QList<NativeEmotePosition> emotes;
        restoreAppearance(query.value(10).toByteArray(), user, emotes);
        ChatMessage message(query.value(0).toString(), query.value(9).toString(),
                            user, query.value(4).toString(), platform);
        const QString type = query.value(5).toString();
        static const QHash<QString, MessageType> types{
            {"action", MessageType::Action}, {"system", MessageType::System},
            {"subscription", MessageType::Subscription}, {"raid", MessageType::Raid},
            {"announcement", MessageType::Announcement}};
        message.setMessageType(types.value(type, MessageType::Chat));
        message.setTimestamp(QDateTime::fromSecsSinceEpoch(query.value(6).toLongLong()));
        message.setDeleted(query.value(7).toBool());
        message.setNativeEmotes(emotes);
        messages.append(message);
    }
    std::reverse(messages.begin(), messages.end());
    return messages;
}

const QString messageColumns =
    "SELECT m.message_id, m.user_id, m.username, m.display_name, m.content, "
    "m.message_type, m.timestamp, m.is_deleted, c.platform, c.channel_id, m.raw_data "
    "FROM messages m JOIN channels c ON c.id = m.channel_id WHERE m.channel_id = ? ";
}

QList<ChatMessage> MessageDao::getMessagesForChannel(int channelDbId, int limit, int offset)
{
    if (limit <= 0 || offset < 0) return {};
    QSqlQuery query(Database::instance()->db());
    query.prepare(messageColumns + "ORDER BY m.timestamp DESC, m.id DESC LIMIT ? OFFSET ?");
    query.addBindValue(channelDbId);
    query.addBindValue(limit);
    query.addBindValue(offset);
    return readMessages(query);
}

QList<ChatMessage> MessageDao::getMessagesBefore(int channelDbId, const QString& messageId, int limit)
{
    if (limit <= 0) return {};
    QSqlQuery query(Database::instance()->db());
    query.prepare(messageColumns + (messageId.isEmpty() ? QString() :
                  "AND m.id < (SELECT MIN(id) FROM messages WHERE message_id = ? AND channel_id = ?) ") +
                  "ORDER BY m.id DESC LIMIT ?");
    query.addBindValue(channelDbId);
    if (!messageId.isEmpty()) {
        query.addBindValue(messageId);
        query.addBindValue(channelDbId);
    }
    query.addBindValue(limit);
    return readMessages(query);
}

QList<ChatMessage> MessageDao::searchMessages(int channelDbId, const QString& searchQuery, int limit)
{
    if (limit <= 0) return {};
    QSqlQuery query(Database::instance()->db());
    query.prepare(messageColumns + "AND m.content LIKE ? ESCAPE '\\' "
                  "ORDER BY m.timestamp DESC, m.id DESC LIMIT ?");
    QString escaped = searchQuery;
    escaped.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
    query.addBindValue(channelDbId);
    query.addBindValue("%" + escaped + "%");
    query.addBindValue(limit);
    return readMessages(query);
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
                  "content, message_type, timestamp, is_deleted, raw_data) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(message.id());
    query.addBindValue(channelDbId);
    query.addBindValue(message.user().id());
    query.addBindValue(message.user().username());
    query.addBindValue(message.user().displayName());
    query.addBindValue(message.rawContent());
    query.addBindValue(messageTypeStr);
    query.addBindValue(message.timestamp().toSecsSinceEpoch());
    query.addBindValue(message.isDeleted() ? 1 : 0);
    query.addBindValue(appearanceToJson(message));

    if (!query.exec()) {
        qWarning() << "Failed to insert message:" << query.lastError().text();
        return false;
    }

    return true;
}

bool MessageDao::insertMessages(int channelDbId, const QList<ChatMessage>& messages)
{
    auto& database = Database::instance()->db();
    if (!database.transaction()) return false;

    QSqlQuery known(database);
    known.prepare("SELECT 1 FROM messages WHERE message_id = ? AND channel_id = ?");
    for (const auto& message : messages) {
        known.addBindValue(message.id());
        known.addBindValue(channelDbId);
        if (known.exec() && known.next()) continue;
        if (!insertMessage(channelDbId, message)) {
            known.finish();
            database.rollback();
            return false;
        }
    }
    known.finish();
    return database.commit();
}

bool MessageDao::pruneMessages(int channelDbId, int keep)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare("DELETE FROM messages WHERE channel_id = ? AND id <= "
                  "(SELECT id FROM messages WHERE channel_id = ? ORDER BY id DESC LIMIT 1 OFFSET ?)");
    query.addBindValue(channelDbId);
    query.addBindValue(channelDbId);
    query.addBindValue(keep);
    if (!query.exec()) {
        qWarning() << "Failed to prune messages:" << query.lastError().text();
        return false;
    }
    return true;
}

bool MessageDao::markUserMessagesDeleted(int channelDbId, const QString& userId)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare("UPDATE messages SET is_deleted = 1 WHERE channel_id = ? AND user_id = ?");
    query.addBindValue(channelDbId);
    query.addBindValue(userId);
    if (!query.exec()) {
        qWarning() << "Failed to mark user messages deleted:" << query.lastError().text();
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
