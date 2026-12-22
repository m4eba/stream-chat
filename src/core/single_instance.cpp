#include "single_instance.h"
#include <QDataStream>
#include <QDebug>

SingleInstance::SingleInstance(const QString& serverName, QObject* parent)
    : QObject(parent)
    , m_serverName(serverName)
{
}

SingleInstance::~SingleInstance()
{
    if (m_server) {
        m_server->close();
    }
}

bool SingleInstance::tryStart()
{
    // Try to connect to an existing server
    QLocalSocket socket;
    socket.connectToServer(m_serverName);

    if (socket.waitForConnected(500)) {
        // Another instance is already running
        socket.disconnectFromServer();
        return false;
    }

    // No server exists - we become the primary instance
    // Remove any stale socket file (e.g., from a crash)
    QLocalServer::removeServer(m_serverName);

    m_server = new QLocalServer(this);
    if (!m_server->listen(m_serverName)) {
        qWarning() << "SingleInstance: Failed to start server:" << m_server->errorString();
        return false;
    }

    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
    return true;
}

void SingleInstance::sendMessage(const QString& message)
{
    QLocalSocket socket;
    socket.connectToServer(m_serverName);

    if (!socket.waitForConnected(1000)) {
        qWarning() << "SingleInstance: Failed to connect to server";
        return;
    }

    QByteArray data = message.toUtf8();
    socket.write(data);
    socket.waitForBytesWritten(1000);
    socket.disconnectFromServer();
}

void SingleInstance::onNewConnection()
{
    QLocalSocket* client = m_server->nextPendingConnection();
    if (!client) {
        return;
    }

    connect(client, &QLocalSocket::readyRead, this, [this, client]() {
        QByteArray data = client->readAll();
        QString message = QString::fromUtf8(data);
        emit messageReceived(message);
    });

    connect(client, &QLocalSocket::disconnected, client, &QLocalSocket::deleteLater);
}
