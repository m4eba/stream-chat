#include "auth_state.h"

AnonymousAuthState::AnonymousAuthState(PlatformType platform)
    : m_platform(platform)
{
}

AuthenticatedAuthState::AuthenticatedAuthState(
    PlatformType platform,
    const QString& userId,
    const QString& username,
    const QString& displayName,
    const QString& accessToken,
    const QString& refreshToken,
    const QDateTime& expiresAt,
    const QUrl& profileImageUrl)
    : m_platform(platform)
    , m_userId(userId)
    , m_username(username)
    , m_displayName(displayName)
    , m_accessToken(accessToken)
    , m_refreshToken(refreshToken)
    , m_expiresAt(expiresAt)
    , m_profileImageUrl(profileImageUrl)
{
}

bool AuthenticatedAuthState::isExpired() const
{
    return !m_expiresAt.isValid() || QDateTime::currentDateTime() >= m_expiresAt;
}

bool AuthenticatedAuthState::needsRefresh() const
{
    // Refresh if less than 5 minutes until expiry
    return !m_expiresAt.isValid() || QDateTime::currentDateTime().addSecs(300) > m_expiresAt;
}
