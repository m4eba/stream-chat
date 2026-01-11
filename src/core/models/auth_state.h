#ifndef AUTH_STATE_H
#define AUTH_STATE_H

#include <QString>
#include <QDateTime>
#include <QUrl>
#include <memory>
#include "platform_type.h"

class AuthState {
public:
    virtual ~AuthState() = default;
    virtual bool isAuthenticated() const = 0;
    virtual PlatformType platform() const = 0;
};

class AnonymousAuthState : public AuthState {
public:
    explicit AnonymousAuthState(PlatformType platform);

    bool isAuthenticated() const override { return false; }
    PlatformType platform() const override { return m_platform; }

private:
    PlatformType m_platform;
};

class AuthenticatedAuthState : public AuthState {
public:
    AuthenticatedAuthState(
        PlatformType platform,
        const QString& userId,
        const QString& username,
        const QString& displayName,
        const QString& accessToken,
        const QString& refreshToken,
        const QDateTime& expiresAt,
        const QUrl& profileImageUrl = QUrl()
    );

    bool isAuthenticated() const override { return true; }
    PlatformType platform() const override { return m_platform; }

    QString userId() const { return m_userId; }
    QString username() const { return m_username; }
    QString displayName() const { return m_displayName; }
    QString accessToken() const { return m_accessToken; }
    QString refreshToken() const { return m_refreshToken; }
    QDateTime expiresAt() const { return m_expiresAt; }
    QUrl profileImageUrl() const { return m_profileImageUrl; }

    bool isExpired() const;
    bool needsRefresh() const;

    void setAccessToken(const QString& token) { m_accessToken = token; }
    void setRefreshToken(const QString& token) { m_refreshToken = token; }
    void setExpiresAt(const QDateTime& dt) { m_expiresAt = dt; }

private:
    PlatformType m_platform;
    QString m_userId;
    QString m_username;
    QString m_displayName;
    QString m_accessToken;
    QString m_refreshToken;
    QDateTime m_expiresAt;
    QUrl m_profileImageUrl;
};

using AuthStatePtr = std::shared_ptr<AuthState>;
using AuthenticatedAuthStatePtr = std::shared_ptr<AuthenticatedAuthState>;

#endif // AUTH_STATE_H
