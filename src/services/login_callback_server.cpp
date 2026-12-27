#include "login_callback_server.h"
#include <QNetworkProxy>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace {
constexpr int MaxRequestSize = 16 * 1024;
constexpr int RequestTimeoutMs = 10000;
}

LoginCallbackServer::LoginCallbackServer(QObject* parent)
    : QObject(parent)
{
    m_server.setProxy(QNetworkProxy::NoProxy);
    connect(&m_server, &QTcpServer::newConnection, this, &LoginCallbackServer::acceptConnections);
}

bool LoginCallbackServer::listen()
{
    return m_server.listen(QHostAddress::LocalHost);
}

void LoginCallbackServer::acceptConnections()
{
    while (auto* socket = m_server.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QTimer::singleShot(RequestTimeoutMs, socket, [socket] { socket->abort(); });
        auto request = std::make_shared<QByteArray>();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, request] {
            *request += socket->readAll();
            if (request->size() > MaxRequestSize) {
                socket->abort();
            } else if (request->contains("\r\n\r\n")) {
                disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
                answer(socket, *request);
            }
        });
    }
}

void LoginCallbackServer::answer(QTcpSocket* socket, const QByteArray& request)
{
    const auto requestLine = request.left(request.indexOf("\r\n")).split(' ');
    const QUrl url = QUrl::fromEncoded(requestLine.value(1));
    const QUrlQuery query(url);
    const bool isLogin = requestLine.first() == "GET" && url.path() == "/oauth"
        && !m_state.isEmpty() && query.queryItemValue("state") == m_state;
    const QString code = isLogin ? query.queryItemValue("code") : QString();

    const QByteArray text = !isLogin ? "This login is not known to Stream Chat."
        : code.isEmpty() ? "The login failed. You can close this window and try again in Stream Chat."
                         : "You can close this window and return to Stream Chat.";
    const QByteArray body = "<!DOCTYPE html><html><head><title>Stream Chat</title></head><body><p>"
        + text + "</p></body></html>";
    socket->write(QByteArray("HTTP/1.1 ") + (isLogin ? "200 OK" : "404 Not Found")
        + "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
          "Referrer-Policy: no-referrer\r\nConnection: close\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->flush();  // The end of a login deletes this server and its sockets
    socket->disconnectFromHost();
    if (!isLogin) return;

    m_state.clear();  // A login has one result
    if (code.isEmpty()) emit failed(query.queryItemValue("error"));
    else emit codeReceived(code);
}
