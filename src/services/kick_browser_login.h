#ifndef KICK_BROWSER_LOGIN_H
#define KICK_BROWSER_LOGIN_H

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QWebSocket>

// Opens kick.com in a browser of its own, with an empty profile, and waits until the user has logged
// in there. The login is a cookie, which a browser started with remote debugging gives out
class KickBrowserLogin : public QObject {
    Q_OBJECT

public:
    explicit KickBrowserLogin(QObject* parent = nullptr);
    ~KickBrowserLogin() override;  // Closes the browser

    // A Chromium based browser, or empty. STREAMCHAT_BROWSER chooses another one
    static QString findBrowser();
    void start();

signals:
    void loggedIn(const QString& sessionToken);
    void failed(const QString& message);

private:
    void poll();
    void readCookies(const QString& message);
    void fail(const QString& message);

    QTemporaryDir m_profile;
    QProcess m_process;
    QWebSocket m_socket;
    QTimer m_timer;
    int m_polls = 0;
    bool m_isDone = false;
};

#endif // KICK_BROWSER_LOGIN_H
