#ifndef CHAT_EVENT_H
#define CHAT_EVENT_H

#include <QString>
#include <QDateTime>
#include <QSharedPointer>
#include "platform_type.h"

enum class ChatEventType {
    Timeout,
    Ban,
    Unban,
    ChatCleared,
    MessageDeleted,
    Subscription,
    Resubscription,
    GiftSubscription,
    Raid
};

class ChatEvent {
public:
    ChatEvent(ChatEventType type, const QString& channelId, PlatformType platform);
    virtual ~ChatEvent() = default;

    ChatEventType type() const { return m_type; }
    QString channelId() const { return m_channelId; }
    PlatformType platform() const { return m_platform; }
    QDateTime timestamp() const { return m_timestamp; }

protected:
    ChatEventType m_type;
    QString m_channelId;
    PlatformType m_platform;
    QDateTime m_timestamp;
};

class TimeoutEvent : public ChatEvent {
public:
    TimeoutEvent(const QString& channelId, PlatformType platform,
                 const QString& userId, const QString& username,
                 int durationSeconds, const QString& reason = QString());

    QString userId() const { return m_userId; }
    QString username() const { return m_username; }
    int durationSeconds() const { return m_durationSeconds; }
    QString reason() const { return m_reason; }

private:
    QString m_userId;
    QString m_username;
    int m_durationSeconds;
    QString m_reason;
};

class BanEvent : public ChatEvent {
public:
    BanEvent(const QString& channelId, PlatformType platform,
             const QString& userId, const QString& username,
             const QString& reason = QString());

    QString userId() const { return m_userId; }
    QString username() const { return m_username; }
    QString reason() const { return m_reason; }

private:
    QString m_userId;
    QString m_username;
    QString m_reason;
};

class UnbanEvent : public ChatEvent {
public:
    UnbanEvent(const QString& channelId, PlatformType platform,
               const QString& userId, const QString& username);

    QString userId() const { return m_userId; }
    QString username() const { return m_username; }

private:
    QString m_userId;
    QString m_username;
};

class ChatClearedEvent : public ChatEvent {
public:
    ChatClearedEvent(const QString& channelId, PlatformType platform);
};

class MessageDeletedEvent : public ChatEvent {
public:
    MessageDeletedEvent(const QString& channelId, PlatformType platform,
                        const QString& messageId, const QString& userId = QString());

    QString messageId() const { return m_messageId; }
    QString userId() const { return m_userId; }

private:
    QString m_messageId;
    QString m_userId;
};

class SubscriptionEvent : public ChatEvent {
public:
    SubscriptionEvent(const QString& channelId, PlatformType platform,
                      const QString& userId, const QString& username,
                      int tier, int months = 1, const QString& message = QString());

    QString userId() const { return m_userId; }
    QString username() const { return m_username; }
    int tier() const { return m_tier; }
    int months() const { return m_months; }
    QString message() const { return m_message; }

private:
    QString m_userId;
    QString m_username;
    int m_tier;
    int m_months;
    QString m_message;
};

class RaidEvent : public ChatEvent {
public:
    RaidEvent(const QString& channelId, PlatformType platform,
              const QString& raiderUserId, const QString& raiderUsername,
              int viewerCount);

    QString raiderUserId() const { return m_raiderUserId; }
    QString raiderUsername() const { return m_raiderUsername; }
    int viewerCount() const { return m_viewerCount; }

private:
    QString m_raiderUserId;
    QString m_raiderUsername;
    int m_viewerCount;
};

using ChatEventPtr = QSharedPointer<ChatEvent>;

#endif // CHAT_EVENT_H
