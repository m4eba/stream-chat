#ifndef CHAT_HISTORY_H
#define CHAT_HISTORY_H

#include <QDate>
#include <QList>
#include <QString>
#include "core/models/chat_message.h"

class ChatProvider;

// The last messages of a channel, read back from its log files
class ChatHistory {
public:
    static constexpr int MAX_MESSAGES = 100;

    // Oldest first, marked as restored. Uses the raw log, or the plain chat log (name
    // and text only) if there is none. Empty if logging is off.
    static QList<ChatMessage> load(ChatProvider* provider, const QString& channelName);

    // A line of a log, its place there, and the day its file is for
    struct Line {
        QDate date;
        qint64 position = 0;
        QString text;
    };
    // The messages of the plain chat log
    static QList<ChatMessage> parsePlainLog(const QList<Line>& lines, const ChatProvider* provider);
};

#endif // CHAT_HISTORY_H
