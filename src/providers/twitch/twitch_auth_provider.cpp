#include "core/network_urls.h"
#include "twitch_auth_provider.h"
#include "core/logging.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>

const QString TwitchAuthProvider::AUTH_URL = "https://id.twitch.tv/oauth2/authorize";
const QString TwitchAuthProvider::TOKEN_URL = "https://id.twitch.tv/oauth2/token";
const QString TwitchAuthProvider::VALIDATE_URL = "https://id.twitch.tv/oauth2/validate";
const QString TwitchAuthProvider::REVOKE_URL = "https://id.twitch.tv/oauth2/revoke";

TwitchAuthProvider::TwitchAuthProvider(QObject* parent)
    : AuthProvider(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

void TwitchAuthProvider::setClientId(const QString& clientId)
{
    m_clientId = clientId;
}

void TwitchAuthProvider::setClientSecret(const QString& clientSecret)
{
    m_clientSecret = clientSecret;
}

void TwitchAuthProvider::setRedirectUri(const QString& redirectUri)
{
    m_redirectUri = redirectUri;
}

QStringList TwitchAuthProvider::defaultScopes()
{
    return {
        "chat:read",
        "chat:edit",
        "user:read:email",
        "user:read:emotes",
        "moderator:read:followers"
    };
}

QUrl TwitchAuthProvider::getAuthorizationUrl(const QString& state)
{
    QUrl url(AUTH_URL);
    QUrlQuery query;

    query.addQueryItem("client_id", m_clientId);
    query.addQueryItem("redirect_uri", m_redirectUri);
    query.addQueryItem("response_type", "code");
    query.addQueryItem("scope", defaultScopes().join(" "));
    query.addQueryItem("state", state);

    url.setQuery(query);
    return url;
}

void TwitchAuthProvider::exchangeCodeForTokens(const QString& code)
{
    QUrl url(TOKEN_URL);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");

    QUrlQuery postData;
    postData.addQueryItem("client_id", m_clientId);
    postData.addQueryItem("client_secret", m_clientSecret);
    postData.addQueryItem("code", code);
    postData.addQueryItem("grant_type", "authorization_code");
    postData.addQueryItem("redirect_uri", m_redirectUri);

    QNetworkReply* reply = m_networkManager->post(request, postData.toString(QUrl::FullyEncoded).toUtf8());

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            emit authenticationFailed(reply->errorString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();

        QString accessToken = obj["access_token"].toString();
        QString refreshToken = obj["refresh_token"].toString();
        int expiresIn = obj["expires_in"].toInt();

        QDateTime expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

        // Now validate to get user info
        validateToken(accessToken);

        emit tokenRefreshed(accessToken, refreshToken, expiresAt);
    });
}

void TwitchAuthProvider::refreshAccessToken(const QString& refreshToken)
{
    qCDebug(lcAuth) << "[TwitchAuth] Refreshing access token via proxy...";

    // Use proxy server for token refresh (it has the client credentials)
    QUrl url(apiProxyBaseUrl() + "/twitch/auth/refresh");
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
            qCDebug(lcAuth) << "[TwitchAuth] Refresh failed:" << reply->errorString();
            qCDebug(lcAuth) << "[TwitchAuth] Response:" << responseData;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 400 || status == 401) emit refreshRejected();
            emit errorOccurred(reply->errorString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(responseData);
        QJsonObject obj = doc.object();

        if (obj.contains("error")) {
            qCDebug(lcAuth) << "[TwitchAuth] Refresh error:" << obj["error"].toString();
            emit refreshRejected();
            emit errorOccurred(obj["error"].toString());
            return;
        }

        QString accessToken = obj["access_token"].toString();
        QString newRefreshToken = obj["refresh_token"].toString();
        int expiresIn = obj["expires_in"].toInt();

        QDateTime expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

        qCDebug(lcAuth) << "[TwitchAuth] Token refreshed successfully, expires in" << expiresIn << "seconds";
        emit tokenRefreshed(accessToken, newRefreshToken, expiresAt);
    });
}

void TwitchAuthProvider::validateToken(const QString& accessToken)
{
    QUrl url(VALIDATE_URL);
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", ("OAuth " + accessToken).toUtf8());

    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            emit tokenValidated(false, QString(), QString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();

        QString userId = obj["user_id"].toString();
        QString login = obj["login"].toString();

        emit tokenValidated(true, userId, login);
    });
}

void TwitchAuthProvider::revokeToken(const QString& accessToken)
{
    QUrl url(REVOKE_URL);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");

    QUrlQuery postData;
    postData.addQueryItem("client_id", m_clientId);
    postData.addQueryItem("token", accessToken);

    QNetworkReply* reply = m_networkManager->post(request, postData.toString(QUrl::FullyEncoded).toUtf8());

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        emit tokenRevoked();
    });
}
