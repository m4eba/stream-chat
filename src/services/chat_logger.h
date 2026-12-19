#ifndef CHAT_LOGGER_H
#define CHAT_LOGGER_H

#include <QObject>
#include <QFile>
#include <QHash>
#include <QSet>
#include <QList>
#include <QDate>
#include <QTimer>
#include "core/models/platform_type.h"
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"

// Channel key for logging (ignores accountId — logs per channel, not per connection)
struct ChannelLogKey {
    PlatformType platform;
    QString channelName;

    bool operator==(const ChannelLogKey& other) const
    {
        return platform == other.platform && channelName == other.channelName;
    }
};

inline uint qHash(const ChannelLogKey& key, uint seed = 0)
{
    return qHash(static_cast<int>(key.platform), seed) ^ qHash(key.channelName, seed);
}

// Per-channel dedup state
struct ChannelLogState {
    QSet<QString> recentMessageIds;
    QList<QString> messageIdOrder;
    QSet<size_t> recentRawHashes;
    QList<size_t> rawHashOrder;
};

class ChatLogger : public QObject {
    Q_OBJECT

public:
    static ChatLogger* instance();

    // Normal logging (formatted)
    void logMessage(PlatformType platform, const QString& channelName, const ChatMessage& message);
    void logEvent(PlatformType platform, const QString& channelName, ChatEventPtr event);

    // Raw logging (verbatim protocol data)
    void logRaw(PlatformType platform, const QString& channelName, const QString& rawData);

    // Captions of a stream. Translations have a file for each language
    void logCaption(PlatformType platform, const QString& channelName, const QDateTime& time, const QString& text);
    void logCaptionTranslation(PlatformType platform, const QString& channelName, const QDateTime& time,
                               const QString& language, const QString& translation);
    // Next to the chat log with the original
    void logChatTranslation(PlatformType platform, const QString& channelName, const ChatMessage& message,
                            const QString& language, const QString& translation);

    void flushAll();

    // Where a channel's log files are; empty if the name cannot be used in a path
    static QString channelDirectory(const QString& basePath, PlatformType platform,
                                    const QString& channelName);

private:
    explicit ChatLogger(QObject* parent = nullptr);

    QFile* getLogFile(const QString& basePath, PlatformType platform,
                      const QString& channelName, const QDate& date,
                      const QString& suffix = ".txt");
    static QString languageSuffix(const QString& language);  // Empty for the original
    static void writeLine(QFile* file, QString line);
    void closeStaleFiles();

    bool isDuplicateMessage(const ChannelLogKey& key, const QString& messageId);
    bool isDuplicateRaw(const ChannelLogKey& key, const QString& rawData);

    static QString platformString(PlatformType platform);
    static QString formatMessageLine(const ChatMessage& message, const QString& text);
    static QString formatEventLine(ChatEventPtr event);

    static ChatLogger* s_instance;
    QHash<QString, QFile*> m_openFiles;
    QHash<ChannelLogKey, ChannelLogState> m_channelState;
    QTimer* m_flushTimer;

    static constexpr int MAX_DEDUP_ENTRIES = 1000;
};

#endif // CHAT_LOGGER_H
