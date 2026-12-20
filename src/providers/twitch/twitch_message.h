#ifndef TWITCH_MESSAGE_H
#define TWITCH_MESSAGE_H

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <optional>
#include "core/models/chat_message.h"

// Parsing of Twitch IRC lines, shared by the live connection and the raw chat logs, and of VOD chats
namespace TwitchMessage {

struct IrcLine {
    QHash<QString, QString> tags;
    QString prefix;   // "login!login@host"
    QString command;
    QString message;  // Everything after the prefix, including the command
    QString text() const;  // What follows the colon
};

std::optional<IrcLine> parseLine(const QString& rawLine);
ChatMessage parseChatMessage(const IrcLine& line, const QString& channelId, const QString& channelName);
ChatMessage parseVodComment(const QJsonObject& comment, const QString& channelId, const QString& channelName);
ChatUser parseUser(const QHash<QString, QString>& tags, const QString& channelName);

} // namespace TwitchMessage

#endif // TWITCH_MESSAGE_H
