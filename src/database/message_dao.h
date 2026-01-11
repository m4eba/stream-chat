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

    bool insertMessage(int channelDbId, const ChatMessage& message);
    bool markMessageDeleted(const QString& messageId);
    bool deleteMessagesForChannel(int channelDbId);

    int getMessageCount(int channelDbId);
};

#endif // MESSAGE_DAO_H
