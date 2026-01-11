#ifndef TWITCH_AUTH_PROVIDER_H
#define TWITCH_AUTH_PROVIDER_H

#include "providers/auth_provider.h"
#include <QNetworkAccessManager>

class TwitchAuthProvider : public AuthProvider {
    Q_OBJECT

public:
    explicit TwitchAuthProvider(QObject* parent = nullptr);

    void setClientId(const QString& clientId);
    void setClientSecret(const QString& clientSecret);
    void setRedirectUri(const QString& redirectUri);

    PlatformType platform() const override { return PlatformType::Twitch; }

    QUrl getAuthorizationUrl(const QString& state) override;
    void exchangeCodeForTokens(const QString& code) override;
    void refreshAccessToken(const QString& refreshToken) override;
    void validateToken(const QString& accessToken) override;
    void revokeToken(const QString& accessToken) override;

    static QStringList defaultScopes();

private:
    QNetworkAccessManager* m_networkManager;
    QString m_clientId;
    QString m_clientSecret;
    QString m_redirectUri;

    static const QString AUTH_URL;
    static const QString TOKEN_URL;
    static const QString VALIDATE_URL;
    static const QString REVOKE_URL;
};

#endif // TWITCH_AUTH_PROVIDER_H
