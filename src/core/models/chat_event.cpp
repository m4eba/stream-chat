#include "chat_event.h"

ChatEvent::ChatEvent(ChatEventType type, const QString& channelId, PlatformType platform)
    : m_type(type)
    , m_channelId(channelId)
    , m_platform(platform)
    , m_timestamp(QDateTime::currentDateTime())
{
}

TimeoutEvent::TimeoutEvent(const QString& channelId, PlatformType platform,
                           const QString& userId, const QString& username,
                           int durationSeconds, const QString& reason)
    : ChatEvent(ChatEventType::Timeout, channelId, platform)
    , m_userId(userId)
    , m_username(username)
    , m_durationSeconds(durationSeconds)
    , m_reason(reason)
{
}

BanEvent::BanEvent(const QString& channelId, PlatformType platform,
                   const QString& userId, const QString& username,
                   const QString& reason)
    : ChatEvent(ChatEventType::Ban, channelId, platform)
    , m_userId(userId)
    , m_username(username)
    , m_reason(reason)
{
}

UnbanEvent::UnbanEvent(const QString& channelId, PlatformType platform,
                       const QString& userId, const QString& username)
    : ChatEvent(ChatEventType::Unban, channelId, platform)
    , m_userId(userId)
    , m_username(username)
{
}

ChatClearedEvent::ChatClearedEvent(const QString& channelId, PlatformType platform)
    : ChatEvent(ChatEventType::ChatCleared, channelId, platform)
{
}

MessageDeletedEvent::MessageDeletedEvent(const QString& channelId, PlatformType platform,
                                         const QString& messageId, const QString& userId)
    : ChatEvent(ChatEventType::MessageDeleted, channelId, platform)
    , m_messageId(messageId)
    , m_userId(userId)
{
}

SubscriptionEvent::SubscriptionEvent(const QString& channelId, PlatformType platform,
                                     const QString& userId, const QString& username,
                                     int tier, int months, const QString& message)
    : ChatEvent(ChatEventType::Subscription, channelId, platform)
    , m_userId(userId)
    , m_username(username)
    , m_tier(tier)
    , m_months(months)
    , m_message(message)
{
}

RaidEvent::RaidEvent(const QString& channelId, PlatformType platform,
                     const QString& raiderUserId, const QString& raiderUsername,
                     int viewerCount)
    : ChatEvent(ChatEventType::Raid, channelId, platform)
    , m_raiderUserId(raiderUserId)
    , m_raiderUsername(raiderUsername)
    , m_viewerCount(viewerCount)
{
}
