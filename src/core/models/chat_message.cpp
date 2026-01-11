#include "chat_message.h"

ChatMessage::ChatMessage()
    : m_timestamp(QDateTime::currentDateTime())
{
}

ChatMessage::ChatMessage(const QString& id,
                         const QString& channelId,
                         const ChatUser& user,
                         const QString& rawContent,
                         PlatformType platform)
    : m_id(id)
    , m_channelId(channelId)
    , m_user(user)
    , m_rawContent(rawContent)
    , m_platform(platform)
    , m_timestamp(QDateTime::currentDateTime())
{
    // By default, add raw content as a single text fragment
    // This will be replaced by parsed fragments later
    if (!rawContent.isEmpty()) {
        m_fragments.push_back(MessageFragment::createText(rawContent));
    }
}
