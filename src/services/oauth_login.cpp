#include "oauth_login.h"
#include "oauth_redirect_listener.h"
#include "core/logging.h"
#include "core/network_urls.h"
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrlQuery>

namespace {
constexpr int POLL_INTERVAL_MS = 2000;
constexpr int REQUEST_TIMEOUT_MS = 15000;
constexpr int SESSION_TIMEOUT_MS = 600000;  // The proxy keeps login sessions for 10 minutes

bool isLoopback(const QUrl& url)
{
    return url.host() == "localhost" || QHostAddress(url.host()).isLoopback();
}
}

OAuthLogin::OAuthLogin(QObject* parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
    , m_listener(new OAuthRedirectListener(this))
{
    m_network->setTransferTimeout(REQUEST_TIMEOUT_MS);
    m_pollTimer.setInterval(POLL_INTERVAL_MS);
    m_pollTimer.setSingleShot(true);
    m_timeout.setInterval(SESSION_TIMEOUT_MS);
    m_timeout.setSingleShot(true);
    connect(&m_pollTimer, &QTimer::timeout, this, &OAuthLogin::pollStatus);
    connect(&m_timeout, &QTimer::timeout, this, [this]() { fail("The login timed out. Please try again."); });
    connect(m_listener, &OAuthRedirectListener::received, this, &OAuthLogin::forwardRedirect);
}

void OAuthLogin::start(PlatformType platform)
{
    cancel();
    m_active = true;
    m_platform = platform;
    m_timeout.start();

    QNetworkRequest request(QUrl(apiProxyBaseUrl() + "/" + platformTypeToString(platform).toLower() + "/auth/url"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto* reply = track(m_network->post(request, QByteArray("{}")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply == m_reply) handleAuthorization(reply);
    });
}

void OAuthLogin::cancel()
{
    if (m_active) finish();
}

void OAuthLogin::handleAuthorization(QNetworkReply* reply)
{
    const auto response = QJsonDocument::fromJson(reply->readAll()).object();
    const QUrl url(response["url"].toString());
    m_state = response["state"].toString();
    if (reply->error() != QNetworkReply::NoError || url.scheme() != "https" || m_state.isEmpty()) {
        qCWarning(lcAuth) << "Login request failed:" << reply->errorString();
        fail("Could not reach the login server. Please try again.");
        return;
    }

    const QUrl redirect(QUrlQuery(url).queryItemValue("redirect_uri", QUrl::FullyDecoded));
    if (isLoopback(redirect) && !isLoopback(QUrl(apiProxyBaseUrl()))) {
        if (!m_listener->listen(redirect, m_state)) {
            fail(QString("Port %1 is in use, so the login cannot be received.").arg(redirect.port(80)));
            return;
        }
    } else {
        m_pollTimer.start();
    }
    emit browserRequired(url);
}

void OAuthLogin::forwardRedirect(const QUrl& target)
{
    // The redirect may arrive after its login was cancelled or replaced
    const QUrlQuery query(target);
    if (!m_active || query.queryItemValue("state", QUrl::FullyDecoded) != m_state) return;
    if (query.hasQueryItem("error")) {
        fail("The login was not approved.");
        return;
    }
    m_forwarded = true;
    QUrl url(apiProxyBaseUrl() + target.path());
    url.setQuery(target.query(QUrl::FullyEncoded), QUrl::StrictMode);
    auto* reply = track(m_network->get(QNetworkRequest(url)));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != m_reply) return;
        if (reply->error() != QNetworkReply::NoError) {
            // errorString() contains the URL and with it the login code.
            qCWarning(lcAuth) << "Login could not be completed:" << reply->error();
            fail("The login server could not complete the login. Please try again.");
            return;
        }
        pollStatus();
    });
}

void OAuthLogin::pollStatus()
{
    const QUrl url(apiProxyBaseUrl() + "/" + platformTypeToString(m_platform).toLower() + "/auth/status/" + m_state);
    auto* reply = track(m_network->get(QNetworkRequest(url)));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply == m_reply) handleStatus(QJsonDocument::fromJson(reply->readAll()).object());
    });
}

void OAuthLogin::handleStatus(const QJsonObject& response)
{
    const QString status = response["status"].toString();
    if (m_forwarded && status == "expired") {
        fail("The login expired. Please try again.");
        return;
    }
    // A local proxy also reports "expired" while it exchanges the code, so
    // there only the session timeout ends a login without a result.
    if (status != "success") {
        m_pollTimer.start();
        return;
    }

    const auto data = response["data"].toObject();
    AccountRecord account;
    account.platform = m_platform;
    account.userId = data["user_id"].toString();
    account.username = data["login"].toString();
    account.displayName = data["display_name"].toString();
    account.accessToken = data["access_token"].toString();
    account.refreshToken = data["refresh_token"].toString();
    account.profileImageUrl = QUrl(data["profile_image_url"].toString());
    account.expiresAt = QDateTime::currentDateTime().addSecs(data["expires_in"].toInt(3600));
    if (account.userId.isEmpty() || account.username.isEmpty() || account.accessToken.isEmpty()) {
        fail("The account details could not be loaded. Please try again.");
        return;
    }
    finish();
    emit succeeded(account);
}

void OAuthLogin::fail(const QString& error)
{
    finish();
    emit failed(error);
}

void OAuthLogin::finish()
{
    m_active = false;
    m_forwarded = false;
    m_pollTimer.stop();
    m_timeout.stop();
    m_state.clear();
    m_listener->close();
    if (auto* reply = m_reply.data()) {
        m_reply.clear();
        reply->abort();
    }
}

QNetworkReply* OAuthLogin::track(QNetworkReply* reply)
{
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    return reply;
}
