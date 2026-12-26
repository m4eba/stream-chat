#ifndef LOGIN_CALLBACK_SERVER_H
#define LOGIN_CALLBACK_SERVER_H

#include <QTcpServer>

// Receives the one-time code of a login. The API proxy sends the browser to it, so the
// code only reaches the app on the computer where the user approved the login.
class LoginCallbackServer : public QObject {
    Q_OBJECT

public:
    explicit LoginCallbackServer(QObject* parent = nullptr);

    bool listen();
    quint16 port() const { return m_server.serverPort(); }
    // Requests with another state are not for this login
    void setState(const QString& state) { m_state = state; }

signals:
    void codeReceived(const QString& code);
    void failed(const QString& error);

private:
    void acceptConnections();
    void answer(QTcpSocket* socket, const QByteArray& request);

    QTcpServer m_server;
    QString m_state;
};

#endif
