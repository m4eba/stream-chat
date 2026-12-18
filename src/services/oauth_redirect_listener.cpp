#include "oauth_redirect_listener.h"
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

namespace {
constexpr int MAX_REQUEST_BYTES = 16384;

void respond(QTcpSocket* socket, const QByteArray& status, const QByteArray& message, bool openApp)
{
    const QByteArray body =
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>StreamChat</title>"
        "<style>body{font:18px sans-serif;background:#0e0e10;color:#efeff1;text-align:center;padding:20vh 24px}"
        "a{display:inline-block;margin-top:24px;padding:14px 24px;border-radius:8px;background:#772ce8;"
        "color:#fff;text-decoration:none}</style></head><body><p>" + message + "</p>"
        "<a href=\"streamchat://oauth\">Return to StreamChat</a>" +
        (openApp ? "<script>location.href='streamchat://oauth'</script>" : "") + "</body></html>";
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\n"
                  "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}
}

OAuthRedirectListener::OAuthRedirectListener(QObject* parent)
    : QObject(parent)
    , m_worker(new QObject)
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
}

OAuthRedirectListener::~OAuthRedirectListener()
{
    if (!m_thread.isRunning()) delete m_worker;
    m_thread.quit();
    m_thread.wait();
}

bool OAuthRedirectListener::listen(const QUrl& redirect, const QString& state)
{
    close();
    m_thread.start();
    bool listening = false;
    QMetaObject::invokeMethod(m_worker, [this, redirect, state, &listening]() {
        m_path = redirect.path();
        m_state = state;
        m_server = new QTcpServer(m_worker);
        connect(m_server, &QTcpServer::newConnection, m_server, [this]() {
            while (auto* socket = m_server->nextPendingConnection()) {
                // The answer may still be on its way when the server is deleted
                socket->setParent(m_worker);
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() { readRequest(socket); });
            }
        });
        listening = m_server->listen(QHostAddress::LocalHost, redirect.port(80));
    }, Qt::BlockingQueuedConnection);
    return listening;
}

void OAuthRedirectListener::close()
{
    if (!m_thread.isRunning()) return;
    QMetaObject::invokeMethod(m_worker, [this]() {
        delete m_server;
        m_server = nullptr;
    }, Qt::BlockingQueuedConnection);
}

void OAuthRedirectListener::readRequest(QTcpSocket* socket)
{
    // Wait for the complete header; the request line is all that is needed.
    const QByteArray data = socket->peek(MAX_REQUEST_BYTES);
    if (!data.contains("\r\n\r\n")) {
        if (data.size() >= MAX_REQUEST_BYTES) socket->abort();
        return;
    }
    disconnect(socket, &QTcpSocket::readyRead, socket, nullptr);
    socket->readAll();

    const auto requestLine = data.left(data.indexOf("\r\n")).split(' ');
    const QUrl target = requestLine.size() == 3 && requestLine[0] == "GET"
        ? QUrl::fromEncoded(requestLine[1], QUrl::StrictMode) : QUrl();
    if (!m_server || !m_server->isListening() || target.path() != m_path ||
        QUrlQuery(target).queryItemValue("state", QUrl::FullyDecoded) != m_state) {
        respond(socket, "404 Not Found", "This login is no longer active.", false);
        return;
    }
    m_server->close();
    respond(socket, "200 OK", "Return to StreamChat to finish the login.", true);
    emit received(target);
}
