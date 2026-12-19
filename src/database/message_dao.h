#ifndef MESSAGE_DAO_H
#define MESSAGE_DAO_H

#include <QObject>
#include <QList>
#include "core/models/chat_message.h"

class MessageDao : public QObject {
    Q_OBJECT

public:
    explicit MessageDao(QObject* parent = nullptr);

    QList<ChatMessage> getMessagesForChannel(int channelDbId, int limit = 100, int offset = 0);
    QList<ChatMessage> searchMessages(int channelDbId, const QString& query, int limit = 100);

    // Messages stored before the given one, or the newest ones without an id
    QList<ChatMessage> getMessagesBefore(int channelDbId, const QString& messageId, int limit);

    bool insertMessage(int channelDbId, const ChatMessage& message);
    bool insertMessages(int channelDbId, const QList<ChatMessage>& messages);  // Skips known ones
    bool pruneMessages(int channelDbId, int keep);
    bool markMessageDeleted(const QString& messageId);
    bool markUserMessagesDeleted(int channelDbId, const QString& userId);
    bool deleteMessagesForChannel(int channelDbId);

    int getMessageCount(int channelDbId);
};

#endif // MESSAGE_DAO_H
