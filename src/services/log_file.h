#ifndef LOG_FILE_H
#define LOG_FILE_H

#include <QDate>
#include <QHash>
#include <QList>
#include <QString>
#include <optional>
#include "core/models/chat_message.h"
#include "core/models/message_query.h"
#include "providers/kick/kick_message.h"

// Reads the files written by ChatLogger

using KickBadges = QHash<QString, KickMessage::SubscriberBadges>;  // By channel name

struct LogFile {
    QString path;
    NamedChannel channel;
    QDate date;
};

struct LogEntry {
    ChatMessage message;
    NamedChannel channel;
    bool fromRawLog = false;  // Plain text logs have no colors, badges or emotes
};

// Channels that have a folder in either log location, sorted by name
QList<NamedChannel> loggedChannels(const QString& chatLogPath, const QString& rawLogPath);
// Value for in:. Names the platform if the other one has a channel of the same name.
QString channelModifierValue(const NamedChannel& channel, const QList<NamedChannel>& all);

// Files of a channel in both log locations
QList<LogFile> logFiles(const NamedChannel& channel, const QString& chatLogPath, const QString& rawLogPath);

// Message of a line that starts at the offset, if it has one
std::optional<LogEntry> parseLogLine(const QByteArray& line, const LogFile& file, qint64 offset,
                                     const KickBadges& kickBadges);

// The same for a line of the plain log only
std::optional<ChatMessage> parsePlainLine(const QString& line, const LogFile& file, qint64 offset,
                                          const QString& channelId = {});

// Sorts by time and leaves out plain copies of messages that are in the raw log
QList<LogEntry> mergeLogs(const QList<LogEntry>& found);

#endif // LOG_FILE_H
