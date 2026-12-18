#include "oauth_login.h"
#include "core/logging.h"
#include "core/network_urls.h"
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

namespace {
constexpr int POLL_INTERVAL_MS = 2000;
constexpr int REQUEST_TIMEOUT_MS = 15000;
constexpr int SESSION_TIMEOUT_MS = 600000;  // The proxy keeps login sessions for 10 minutes
constexpr int MAX_REQUEST_BYTES = 16384;

bool isLoopback(const QUrl& url)
{
    return url.host() == "localhost" || QHostAddress(url.host()).isLoopback();
}

void respond(QTcpSocket* socket, const QByteArray& status, const QString& message)
{
    const QByteArray body = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>StreamChat</title>"
        "<style>body{font:18px sans-serif;background:#0e0e10;color:#efeff1;text-align:center;padding:20vh 24px}"
        "a{display:inline-block;margin-top:24px;padding:14px 24px;border-radius:8px;background:#772ce8;"
        "color:#fff;text-decoration:none}</style></head><body><p>%1</p>"
        "<a href=\"streamchat://oauth\">Return to StreamChat</a></body></html>")
        .arg(message.toHtmlEscaped()).toUtf8();
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\n"
                  "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}
}

OAuthLogin::OAuthLogin(QObject* parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
    , m_server(new QTcpServer(this))
{
    m_network->setTransferTimeout(REQUEST_TIMEOUT_MS);
    m_pollTimer.setInterval(POLL_INTERVAL_MS);
    m_pollTimer.setSingleShot(true);
    m_timeout.setInterval(SESSION_TIMEOUT_MS);
    m_timeout.setSingleShot(true);
    connect(&m_pollTimer, &QTimer::timeout, this, &OAuthLogin::pollStatus);
    connect(&m_timeout, &QTimer::timeout, this, [this]() { fail("The login timed out. Please try again."); });
    connect(m_server, &QTcpServer::newConnection, this, [this]() {
        while (auto* socket = m_server->nextPendingConnection()) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { readRedirect(socket); });
        }
    });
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
    if (m_active) finish("The login was cancelled.");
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
        if (!listenForRedirect(redirect)) {
            fail(QString("Port %1 is in use, so the login cannot be received.").arg(redirect.port(80)));
            return;
        }
    } else {
        m_pollTimer.start();
    }
    emit browserRequired(url);
}

bool OAuthLogin::listenForRedirect(const QUrl& redirect)
{
    m_redirectPath = redirect.path();
    return m_server->listen(QHostAddress::LocalHost, redirect.port(80));
}

void OAuthLogin::readRedirect(QTcpSocket* socket)
{
    // Wait for the complete header; the request line is all that is needed.
    const QByteArray data = socket->peek(MAX_REQUEST_BYTES);
    if (!data.contains("\r\n\r\n")) {
        if (data.size() >= MAX_REQUEST_BYTES) socket->abort();
        return;
    }
    socket->disconnect(this);
    socket->readAll();

    const auto requestLine = data.left(data.indexOf("\r\n")).split(' ');
    const QUrl target = requestLine.size() == 3 && requestLine[0] == "GET"
        ? QUrl::fromEncoded(requestLine[1], QUrl::StrictMode) : QUrl();
    if (!m_active || target.path() != m_redirectPath ||
        QUrlQuery(target).queryItemValue("state", QUrl::FullyDecoded) != m_state) {
        respond(socket, "404 Not Found", "This login is no longer active.");
        return;
    }
    if (m_forwarded) {
        respond(socket, "200 OK", "The login is already being completed.");
        return;
    }

    m_browser = socket;
    if (QUrlQuery(target).hasQueryItem("error")) {
        fail("The login was not approved.");
        return;
    }
    m_forwarded = true;
    forwardRedirect(target);
}

void OAuthLogin::forwardRedirect(const QUrl& target)
{
    QUrl url(apiProxyBaseUrl() + m_redirectPath);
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
    finish("You are logged in.");
    emit succeeded(account);
}

void OAuthLogin::fail(const QString& error)
{
    finish(error);
    emit failed(error);
}

void OAuthLogin::finish(const QString& browserMessage)
{
    m_active = false;
    m_forwarded = false;
    m_pollTimer.stop();
    m_timeout.stop();
    m_state.clear();
    m_server->close();
    if (m_browser) respond(m_browser, "200 OK", browserMessage);
    m_browser.clear();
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
