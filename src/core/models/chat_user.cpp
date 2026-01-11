#include "chat_user.h"

ChatUser::ChatUser(const QString& id,
                   const QString& username,
                   const QString& displayName,
                   PlatformType platform)
    : m_id(id)
    , m_username(username)
    , m_displayName(displayName)
    , m_platform(platform)
{
}
