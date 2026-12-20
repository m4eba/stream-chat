#ifndef LOG_REPLAY_H
#define LOG_REPLAY_H

#include <QDate>
#include "replay_source.h"

class ChatProvider;
class QFile;

/**
 * The chat as this app logged it: the raw log, or the plain one where there is
 * no raw one. The files of a busy day are large, so only parts of them are read.
 */
class LogReplay : public ChatReplaySource {
public:
    LogReplay(const Vod& vod, const QString& channelName);
    ~LogReplay() override;
    void load(qint64 from, bool withEarlier, const Handler& handler) override;

private:
    struct Log {
        QString path;
        QDate date;
        bool isRaw = false;
    };

    Log logOf(const QDate& date) const;
    ReplayPage read(qint64 from, bool withEarlier) const;
    QList<ChatMessage> readPart(QFile& file, const Log& log, qint64 start, qint64 end) const;

    static constexpr qint64 PART = 256 * 1024;
    static constexpr qint64 EARLIER_PART = 64 * 1024;

    const QDateTime m_end;
    QString m_rawFolder;
    QString m_plainFolder;
    std::unique_ptr<ChatProvider> m_parser;
};

#endif // LOG_REPLAY_H
