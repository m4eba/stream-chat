#ifndef MESSAGE_MATCHER_H
#define MESSAGE_MATCHER_H

#include "chat_message.h"
#include "message_query.h"

// Checks messages against the words, from: and mentions: of a query. Channel and time are up to
// the caller, as they are known before a message is read. Words and mentions can also be in the
// translation.
class MessageMatcher {
public:
    explicit MessageMatcher(const MessageQuery& query);

    bool matches(const ChatMessage& message) const;

private:
    QStringList m_words;
    QList<QRegularExpression> m_users;
    QList<QRegularExpression> m_mentions;
};

#endif // MESSAGE_MATCHER_H
