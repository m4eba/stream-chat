#ifndef AUTH_PROVIDER_H
#define AUTH_PROVIDER_H

#include <QObject>
#include <QUrl>
#include <memory>
#include "core/models/platform_type.h"
#include "core/models/auth_state.h"

class AuthProvider : public QObject {
    Q_OBJECT

public:
    explicit AuthProvider(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~AuthProvider() = default;

    virtual PlatformType platform() const = 0;

    // Get the OAuth authorization URL
    virtual QUrl getAuthorizationUrl(const QString& state) = 0;

    // Exchange authorization code for tokens
    virtual void exchangeCodeForTokens(const QString& code) = 0;

    // Refresh access token
    virtual void refreshAccessToken(const QString& refreshToken) = 0;

    // Validate current token
    virtual void validateToken(const QString& accessToken) = 0;

    // Revoke token (logout)
    virtual void revokeToken(const QString& accessToken) = 0;

signals:
    void authenticationSucceeded(AuthenticatedAuthStatePtr authState);
    void authenticationFailed(const QString& error);
    void tokenRefreshed(const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt);
    void tokenValidated(bool valid, const QString& userId, const QString& username);
    void tokenRevoked();
    void refreshRejected();  // The login itself is no good any more. Followed by errorOccurred
    void errorOccurred(const QString& error);
};

using AuthProviderPtr = std::shared_ptr<AuthProvider>;

#endif // AUTH_PROVIDER_H
