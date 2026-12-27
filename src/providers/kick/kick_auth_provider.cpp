#include "core/network_urls.h"
#include "kick_auth_provider.h"
#include "core/logging.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>


KickAuthProvider::KickAuthProvider(QObject* parent)
    : AuthProvider(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

QUrl KickAuthProvider::getAuthorizationUrl(const QString& state)
{
    // Kick OAuth is handled through the proxy server
    // This method returns the proxy URL for the OAuth flow
    Q_UNUSED(state)
    return QUrl(apiProxyBaseUrl() + "/kick/auth/url");
}

void KickAuthProvider::exchangeCodeForTokens(const QString& code)
{
    // The proxy server handles the code exchange via the callback
    // This method is not directly used for Kick OAuth
    Q_UNUSED(code)
    emit authenticationFailed("Use the OAuth flow through the proxy server");
}

void KickAuthProvider::refreshAccessToken(const QString& refreshToken)
{
    qCDebug(lcAuth) << "[KickAuth] Refreshing access token via proxy...";

    QUrl url(apiProxyBaseUrl() + "/kick/auth/refresh");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject body;
    body["refresh_token"] = refreshToken;
    QByteArray postData = QJsonDocument(body).toJson();

    QNetworkReply* reply = m_networkManager->post(request, postData);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        QByteArray responseData = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            qCDebug(lcAuth) << "[KickAuth] Refresh failed:" << reply->errorString();
            qCDebug(lcAuth) << "[KickAuth] Response:" << responseData;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 400 || status == 401) emit refreshRejected();
            emit errorOccurred(reply->errorString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(responseData);
        QJsonObject obj = doc.object();

        if (obj.contains("error")) {
            qCDebug(lcAuth) << "[KickAuth] Refresh error:" << obj["error"].toString();
            emit refreshRejected();
            emit errorOccurred(obj["error"].toString());
            return;
        }

        QString accessToken = obj["access_token"].toString();
        QString newRefreshToken = obj["refresh_token"].toString();
        int expiresIn = obj["expires_in"].toInt();

        QDateTime expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

        qCDebug(lcAuth) << "[KickAuth] Token refreshed successfully, expires in" << expiresIn << "seconds";
        emit tokenRefreshed(accessToken, newRefreshToken, expiresAt);
    });
}

void KickAuthProvider::validateToken(const QString& accessToken)
{
    // Validate by fetching user info from Kick API
    qCDebug(lcAuth) << "[KickAuth] Validating token...";

    QUrl url("https://api.kick.com/public/v1/users/me");
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", ("Bearer " + accessToken).toUtf8());
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            qCDebug(lcAuth) << "[KickAuth] Token validation failed:" << reply->errorString();
            emit tokenValidated(false, QString(), QString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();
        QJsonObject user = obj["data"].toObject();
        if (user.isEmpty()) {
            user = obj;
        }

        QString userId = QString::number(user["user_id"].toInt());
        if (userId == "0") {
            userId = QString::number(user["id"].toInt());
        }
        QString username = user["slug"].toString();
        if (username.isEmpty()) {
            username = user["username"].toString();
        }

        qCDebug(lcAuth) << "[KickAuth] Token validated for user:" << username;
        emit tokenValidated(true, userId, username);
    });
}

void KickAuthProvider::revokeToken(const QString& accessToken)
{
    // Kick doesn't have a public revoke endpoint
    // Just emit that the token was revoked locally
    Q_UNUSED(accessToken)
    qCDebug(lcAuth) << "[KickAuth] Token revoked (local only)";
    emit tokenRevoked();
}
