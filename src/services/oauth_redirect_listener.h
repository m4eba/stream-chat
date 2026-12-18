#ifndef OAUTH_REDIRECT_LISTENER_H
#define OAUTH_REDIRECT_LISTENER_H

#include <QObject>
#include <QThread>
#include <QUrl>

class QTcpServer;
class QTcpSocket;

/**
 * Receives one OAuth redirect on localhost.
 *
 * The server runs in its own thread: Android stops the main event loop while
 * the browser is in front, and the browser would wait for an answer.
 */
class OAuthRedirectListener : public QObject {
    Q_OBJECT

public:
    explicit OAuthRedirectListener(QObject* parent = nullptr);
    ~OAuthRedirectListener() override;

    bool listen(const QUrl& redirect, const QString& state);
    void close();

signals:
    void received(const QUrl& target);  // Path and query of the redirect

private:
    void readRequest(QTcpSocket* socket);

    QThread m_thread;
    QObject* m_worker;     // Lives in m_thread and owns the server
    QTcpServer* m_server = nullptr;
    QString m_path;        // Only used in m_thread while listening
    QString m_state;
};

#endif // OAUTH_REDIRECT_LISTENER_H
