#ifndef DESKTOP_TEST_HARNESS_H
#define DESKTOP_TEST_HARNESS_H

#include <QObject>
#include <QTcpServer>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QTemporaryDir>
#include <QPointer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <functional>
#include <memory>
#include "ui/main_window.h"
#include "services/chat_tab_manager.h"

class DesktopTestHarness : public QObject {
public:
    explicit DesktopTestHarness(const QString& persistentRoot = {});
    ~DesktopTestHarness() override;
    MainWindow* window() const { return m_window.get(); }
    TabChatWidget* tabs() const;
    int open(const QString& name, int accountId = 0);
    int addAccount(const QString& username, PlatformType platform = PlatformType::Twitch);
    void clear();
    bool connected(const QString& name, int accountId = 0) const;
    void publish(const QString& channel, const QString& text, const QString& id = {}, const QString& user = "Fixture");
    void disconnectChat(const QString& channel);
    void setLive(const QString& channel, bool live);
    QStringList frames;
    QStringList httpRequests;
    QHash<QString, QByteArray> httpBodies;  // The last one by path
    // What /twitch/emotes/user answers, keyed by access token; a token that is
    // in signInAgain lacks the permission
    QHash<QString, QJsonArray> userEmotes;
    QHash<QString, QByteArray> files;  // Answers by path, e.g. pictures
    QSet<QString> signInAgain;
    std::function<QByteArray(const QByteArray& body)> twitchGql;
    // What kick.com answers with the login of the request, empty without one
    std::function<QByteArray(const QString& path, const QString& sessionToken)> kickWeb;
    QString root() const { return m_root; }
    QJsonObject snapshot() const;

    static QPushButton* button(QWidget* widget, const QString& text);
    static QWidget* tabHandle(FlowTabBar* bar, int tabId);
    static bool drag(QWidget* source, const QPoint& from, QWidget* target,
                     const QPoint& to, bool cancel = false);
    static QJsonObject persistedSession(const QString& root, const QString& operation);

private:
    void serveHttp();
    void acceptChat();
    void receiveChat(QWebSocket* socket, const QString& frame);
    QTemporaryDir m_temp;
    QString m_root;
    QTcpServer m_http;
    QWebSocketServer m_chat{QStringLiteral("Local IRC fixture"), QWebSocketServer::NonSecureMode};
    QList<QPointer<QWebSocket>> m_clients;
    QHash<QString, bool> m_live;  // Others are live if the app thinks so
    std::unique_ptr<MainWindow> m_window;
    int m_messageSequence = 0;
};

#endif
