#ifndef REPLAY_SOURCE_H
#define REPLAY_SOURCE_H

#include <QObject>
#include <functional>
#include <memory>
#include "core/models/chat_message.h"
#include "core/models/vod.h"

class ChatProvider;
class QDate;

struct ReplayPage {
    QList<ChatMessage> messages;  // Oldest first. May repeat some, or begin earlier than asked
    qint64 next = 0;              // Where to continue
    bool isEnd = false;           // Nothing comes after it, at least for now
    QString error;
};

/**
 * Where the old messages of a chat come from. Times are milliseconds since 1970.
 */
class ChatReplaySource : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<void(const ReplayPage& page)>;

    // Messages from that time on. withEarlier: also some from before it.
    // Nothing is called any more when the source is gone
    virtual void load(qint64 from, bool withEarlier, const Handler& handler) = 0;

    static std::unique_ptr<ChatReplaySource> platform(const Vod& vod);
    static std::unique_ptr<ChatReplaySource> localLogs(const Vod& vod, const QString& channelName);

protected:
    // Tells if the platform sends messages, but none of them could be read until now. Empty if it is fine
    QString readError(PlatformType platform, qsizetype entries, qsizetype readable);

private:
    static constexpr int MANY_UNREADABLE = 10;  // A few can be odd ones

    bool m_hasRead = false;
    qsizetype m_unreadable = 0;
};

#endif // REPLAY_SOURCE_H
