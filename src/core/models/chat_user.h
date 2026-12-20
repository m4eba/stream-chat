#ifndef CHAT_USER_H
#define CHAT_USER_H

#include <QString>
#include <QUrl>
#include <QColor>
#include <QStringList>
#include <QSharedPointer>
#include "platform_type.h"

struct UserBadge {
    QString id;
    QString name;
    QUrl imageUrl;
    QString description;

    bool isValid() const { return !id.isEmpty(); }
};

class ChatUser {
public:
    ChatUser() = default;
    ChatUser(const QString& id,
             const QString& username,
             const QString& displayName,
             PlatformType platform);

    QString id() const { return m_id; }
    QString username() const { return m_username; }
    QString displayName() const { return m_displayName; }
    QString shownName() const { return m_displayName.isEmpty() ? m_username : m_displayName; }
    PlatformType platform() const { return m_platform; }
    QColor color() const { return m_color; }
    QUrl profileImageUrl() const { return m_profileImageUrl; }

    bool isModerator() const { return m_isModerator; }
    bool isSubscriber() const { return m_isSubscriber; }
    bool isVip() const { return m_isVip; }
    bool isBroadcaster() const { return m_isBroadcaster; }
    bool isVerified() const { return m_isVerified; }

    QList<UserBadge> badges() const { return m_badges; }

    void setColor(const QColor& color) { m_color = color; }
    void setProfileImageUrl(const QUrl& url) { m_profileImageUrl = url; }
    void setModerator(bool value) { m_isModerator = value; }
    void setSubscriber(bool value) { m_isSubscriber = value; }
    void setVip(bool value) { m_isVip = value; }
    void setBroadcaster(bool value) { m_isBroadcaster = value; }
    void setVerified(bool value) { m_isVerified = value; }
    void setBadges(const QList<UserBadge>& badges) { m_badges = badges; }
    void addBadge(const UserBadge& badge) { m_badges.append(badge); }

    bool isValid() const { return !m_id.isEmpty(); }

private:
    QString m_id;
    QString m_username;
    QString m_displayName;
    PlatformType m_platform = PlatformType::Twitch;
    QColor m_color = QColor("#9147FF"); // Default Twitch purple
    QUrl m_profileImageUrl;

    bool m_isModerator = false;
    bool m_isSubscriber = false;
    bool m_isVip = false;
    bool m_isBroadcaster = false;
    bool m_isVerified = false;

    QList<UserBadge> m_badges;
};

using ChatUserPtr = QSharedPointer<ChatUser>;

#endif // CHAT_USER_H
