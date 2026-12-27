#ifndef KICK_BROWSER_LOGIN_H
#define KICK_BROWSER_LOGIN_H

#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QWebSocket>
#include <memory>

// Opens kick.com in a browser of its own, with an empty profile, and waits until the user has logged
// in there. The login is a cookie, which a browser started with remote debugging gives out
class KickBrowserLogin : public QObject {
    Q_OBJECT

public:
    explicit KickBrowserLogin(QObject* parent = nullptr);
    ~KickBrowserLogin() override;  // Closes the browser, without waiting for it

    // A Chromium based browser, or empty. STREAMCHAT_BROWSER chooses another one
    static QString findBrowser();
    void start();

signals:
    void loggedIn(const QString& sessionToken);
    void failed(const QString& message);

private:
    void poll();
    void connectToBrowser();
    void readCookies(const QString& message);
    void fail(const QString& message);

    std::shared_ptr<QTemporaryDir> m_profile;  // Deleted once the browser has ended
    QProcess* m_process;
    QNetworkAccessManager m_network;
    QWebSocket m_socket;
    QTimer m_timer;
    int m_port = 0;
    int m_polls = 0;
    bool m_isDone = false;
};

#endif // KICK_BROWSER_LOGIN_H
