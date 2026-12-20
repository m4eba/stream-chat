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

// Reads the files written by ChatLogger. What was said in a stream is a message of the type Speech.

using KickBadges = QHash<QString, KickMessage::SubscriberBadges>;  // By channel name

struct LogPaths {
    QString chat;
    QString raw;
    QString transcripts;

    static LogPaths fromSettings();
};

struct LogFile {
    enum class Kind { Chat, Speech };

    QString path;
    NamedChannel channel;
    QDate date;
    Kind kind = Kind::Chat;
    QString language;  // Of a translation, as in the file name. Empty for the original.
};

struct LogEntry {
    ChatMessage message;
    NamedChannel channel;
    bool fromRawLog = false;  // Plain text logs have no colors, badges or emotes
};

// Channels that have a folder in any log location, sorted by name
QList<NamedChannel> loggedChannels(const LogPaths& paths);
// Value for in:. Names the platform if the other one has a channel of the same name.
QString channelModifierValue(const NamedChannel& channel, const QList<NamedChannel>& all);

// Files of a channel in all log locations, those of the raw log first
QList<LogFile> logFiles(const NamedChannel& channel, const LogPaths& paths);

// Message of a line that starts at the offset, if it has one
std::optional<LogEntry> parseLogLine(const QByteArray& line, const LogFile& file, qint64 offset,
                                     const KickBadges& kickBadges);

// The same for a line of the plain log only
std::optional<ChatMessage> parsePlainLine(const QString& line, const LogFile& file, qint64 offset,
                                          const QString& channelId = {});

// Whether both are the same message, also if one is from the raw log and the other from the plain one
bool isSameEntry(const LogEntry& a, const LogEntry& b);

// Sorts by time, and leaves out repeated messages and plain copies of those that are in the raw log
QList<LogEntry> mergeLogs(const QList<LogEntry>& found);

#endif // LOG_FILE_H
