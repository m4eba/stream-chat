#ifndef KICK_AUTH_PROVIDER_H
#define KICK_AUTH_PROVIDER_H

#include "providers/auth_provider.h"
#include <QNetworkAccessManager>

class KickAuthProvider : public AuthProvider {
    Q_OBJECT

public:
    explicit KickAuthProvider(QObject* parent = nullptr);

    PlatformType platform() const override { return PlatformType::Kick; }

    QUrl getAuthorizationUrl(const QString& state) override;
    void exchangeCodeForTokens(const QString& code) override;
    void refreshAccessToken(const QString& refreshToken) override;
    void validateToken(const QString& accessToken) override;
    void revokeToken(const QString& accessToken) override;

    static const QString PROXY_URL;

private:
    QNetworkAccessManager* m_networkManager;
};

#endif // KICK_AUTH_PROVIDER_H
