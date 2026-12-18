#ifndef OAUTH_LOGIN_H
#define OAUTH_LOGIN_H

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include "database/account_dao.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTcpSocket;

/**
 * Runs one browser login through the API proxy.
 *
 * Twitch and Kick redirect the browser to localhost. When the proxy runs on
 * another machine, this class listens on that port, passes the redirect on to
 * the proxy and then collects the tokens. With a local proxy, the redirect
 * reaches the proxy directly and this class only polls for the result.
 */
class OAuthLogin : public QObject {
    Q_OBJECT

public:
    explicit OAuthLogin(QObject* parent = nullptr);

    void start(PlatformType platform);
    void cancel();
    bool isActive() const { return m_active; }

signals:
    void browserRequired(const QUrl& url);
    void succeeded(const AccountRecord& account);
    void failed(const QString& error);

private:
    void handleAuthorization(QNetworkReply* reply);
    bool listenForRedirect(const QUrl& redirect);
    void readRedirect(QTcpSocket* socket);
    void forwardRedirect(const QUrl& target);
    void pollStatus();
    void handleStatus(const QJsonObject& response);
    void fail(const QString& error);
    void finish(const QString& browserMessage);
    QNetworkReply* track(QNetworkReply* reply);

    QNetworkAccessManager* m_network;
    QTcpServer* m_server;
    QPointer<QTcpSocket> m_browser;
    QPointer<QNetworkReply> m_reply;
    QTimer m_pollTimer;
    QTimer m_timeout;
    PlatformType m_platform = PlatformType::Twitch;
    QString m_state;
    QString m_redirectPath;
    bool m_active = false;
    bool m_forwarded = false;
};

#endif // OAUTH_LOGIN_H
