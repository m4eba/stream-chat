#ifndef MESSAGE_HISTORY_H
#define MESSAGE_HISTORY_H

#include <QHash>
#include <QObject>
#include <QTimer>
#include "core/models/chat_event.h"
#include "core/models/chat_message.h"
#include "core/models/connection_key.h"

/**
 * Keeps the newest messages of each channel in the database, so older ones can
 * be loaded after the in-memory history ends or the app was restarted.
 */
class MessageHistory : public QObject {
    Q_OBJECT

public:
    static constexpr int MAX_MESSAGES_PER_CHANNEL = 2000;

    static MessageHistory* instance();

    void start();
    void flush();

    // Up to limit messages before the given one, or the newest ones without an id
    QList<ChatMessage> messagesBefore(const ConnectionKey& key, const QString& messageId, int limit);

private:
    explicit MessageHistory(QObject* parent = nullptr);
    void add(const ConnectionKey& key, const ChatMessage& message);
    void onEvent(const ConnectionKey& key, const ChatEventPtr& event);
    static int channelDbId(const ConnectionKey& key);

    QHash<ConnectionKey, QList<ChatMessage>> m_pending;
    QTimer m_flushTimer;
};

#endif // MESSAGE_HISTORY_H
