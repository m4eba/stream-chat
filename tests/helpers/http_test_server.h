#ifndef HTTP_TEST_SERVER_H
#define HTTP_TEST_SERVER_H

#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <memory>

class HttpTestServer : public QObject {
public:
    QTcpServer server;
    QByteArray responseBody = "{}";
    QHash<QByteArray, QByteArray> files;  // By path. If there are any, other paths get a 404
    QList<QByteArray> requestedPaths;
    QByteArray lastRequest;
    int status = 200;
    int requestCount = 0;
    int delayMs = 0;

    HttpTestServer() {
        connect(&server, &QTcpServer::newConnection, this, [this]() {
            while (server.hasPendingConnections()) {
                auto* socket = server.nextPendingConnection();
                auto request = std::make_shared<QByteArray>();
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket, request]() {
                    request->append(socket->readAll());
                    const int headerEnd = request->indexOf("\r\n\r\n");
                    if (headerEnd < 0) return;
                    int contentLength = 0;
                    for (auto header : request->left(headerEnd).split('\n')) {
                        if (header.toLower().startsWith("content-length:"))
                            contentLength = header.mid(15).trimmed().toInt();
                    }
                    if (request->size() < headerEnd + 4 + contentLength) return;
                    lastRequest = *request;
                    ++requestCount;
                    const QByteArray path = request->split(' ').value(1);
                    requestedPaths.append(path);
                    const bool isMissing = !files.isEmpty() && !files.contains(path);
                    const QByteArray body = files.isEmpty() ? responseBody : files.value(path);
                    disconnect(socket, &QTcpSocket::readyRead, socket, nullptr);
                    const QByteArray response = "HTTP/1.1 " + QByteArray::number(isMissing ? 404 : status) + " Test\r\n"
                        "Content-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                        QByteArray::number(body.size()) + "\r\n\r\n" + body;
                    QTimer::singleShot(delayMs, socket, [socket, response]() {
                        socket->write(response);
                        socket->disconnectFromHost();
                    });
                });
            }
        });
        if (!server.listen(QHostAddress::LocalHost)) qFatal("Cannot listen on local HTTP test port");
    }
    QUrl url() const {
        return QUrl(QString("http://127.0.0.1:%1/").arg(server.serverPort()));
    }
};
#endif
