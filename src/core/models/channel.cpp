#include "channel.h"

Channel::Channel(const QString& id,
                 const QString& name,
                 const QString& displayName,
                 PlatformType platform)
    : m_id(id)
    , m_name(name)
    , m_displayName(displayName)
    , m_platform(platform)
{
}
