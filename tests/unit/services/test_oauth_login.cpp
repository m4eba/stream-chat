#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include "helpers/http_test_server.h"
#include "services/oauth_login.h"

namespace {
QByteArray json(const QJsonObject& object) { return QJsonDocument(object).toJson(); }

QByteArray tokens()
{
    return json({{"status", "success"}, {"data", QJsonObject{
        {"user_id", "42"}, {"login", "viewer"}, {"display_name", "Viewer"},
        {"access_token", "access"}, {"refresh_token", "refresh"}, {"expires_in", 100}}}});
}

QByteArray authorization(quint16 port)
{
    const QString redirect = QUrl::toPercentEncoding(
        QString("http://localhost:%1/kick/callback").arg(port));
    return json({{"state", "abc"},
                 {"url", "https://id.example/authorize?state=abc&redirect_uri=" + redirect}});
}
}

class TestOAuthLogin : public QObject {
    Q_OBJECT

    std::unique_ptr<HttpTestServer> proxy;
    QByteArray forwarded;
    int callbackStatus = 200;
    quint16 redirectPort = 0;
    QNetworkAccessManager browser;

    // A wildcard address is not a loopback one, so the login treats it as a remote proxy
    void useRemoteProxy() {
        qputenv("STREAMCHAT_PROXY_URL", QString("http://0.0.0.0:%1").arg(proxy->server.serverPort()).toUtf8());
    }
    QNetworkReply* openRedirect(const QString& pathAndQuery) {
        return browser.get(QNetworkRequest(QUrl(
            QString("http://127.0.0.1:%1%2").arg(redirectPort).arg(pathAndQuery))));
    }

private slots:
    void init() {
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost));
        redirectPort = probe.serverPort();
        probe.close();

        forwarded.clear();
        callbackStatus = 200;
        proxy = std::make_unique<HttpTestServer>();
        proxy->onRequest = [this](const QByteArray& request) {
            proxy->status = 200;
            if (request.startsWith("POST /kick/auth/url")) {
                proxy->responseBody = authorization(redirectPort);
            } else if (request.startsWith("GET /kick/callback")) {
                forwarded = request.left(request.indexOf("\r\n"));
                proxy->status = callbackStatus;
                proxy->responseBody = "done";
            } else {
                proxy->responseBody = tokens();
            }
        };
        useRemoteProxy();
    }
    void cleanup() { qunsetenv("STREAMCHAT_PROXY_URL"); }

    void forwardsTheRedirectAndReturnsTheAccount() {
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        QSignalSpy succeeded(&login, &OAuthLogin::succeeded);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());

        auto* page = openRedirect("/kick/callback?code=a%2Bb%26c&state=abc");
        QSignalSpy pageLoaded(page, &QNetworkReply::finished);
        QVERIFY(succeeded.wait());
        QCOMPARE(forwarded, QByteArray("GET /kick/callback?code=a%2Bb%26c&state=abc HTTP/1.1"));
        const auto account = succeeded.first().first().value<AccountRecord>();
        QCOMPARE(account.platform, PlatformType::Kick);
        QCOMPARE(account.userId, QString("42"));
        QCOMPARE(account.username, QString("viewer"));
        QCOMPARE(account.accessToken, QString("access"));
        QCOMPARE(account.refreshToken, QString("refresh"));
        QVERIFY(account.expiresAt > QDateTime::currentDateTime());

        QVERIFY(!pageLoaded.isEmpty() || pageLoaded.wait());
        const QByteArray body = page->readAll();
        QVERIFY(body.contains("streamchat://oauth"));
        QVERIFY(!login.isActive());
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, redirectPort);
        QVERIFY(!socket.waitForConnected(500));
    }

    void answersTheBrowserWhileTheAppIsPaused() {
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        QSignalSpy succeeded(&login, &OAuthLogin::succeeded);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());

        // Blocking calls keep this thread's event loop from running
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, redirectPort);
        QVERIFY(socket.waitForConnected());
        socket.write("GET /kick/callback?code=x&state=abc HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(socket.waitForReadyRead());
        QVERIFY(socket.readAll().startsWith("HTTP/1.1 200 OK"));
        QVERIFY(succeeded.isEmpty());
        QVERIFY(succeeded.wait());
    }

    void ignoresRedirectsOfAnotherLogin() {
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());
        for (const char* target : {"/kick/callback?code=x&state=other", "/kick/callback?code=x", "/favicon.ico"}) {
            auto* page = openRedirect(target);
            QSignalSpy loaded(page, &QNetworkReply::finished);
            QVERIFY(loaded.wait());
            QCOMPARE(page->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 404);
        }
        QVERIFY(forwarded.isEmpty());
        QVERIFY(login.isActive());
    }

    void reportsADeclinedLogin() {
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        QSignalSpy failed(&login, &OAuthLogin::failed);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());
        openRedirect("/kick/callback?error=access_denied&state=abc");
        QVERIFY(failed.wait());
        QVERIFY(forwarded.isEmpty());
        QVERIFY(!login.isActive());
    }

    void reportsAFailedExchange() {
        callbackStatus = 500;
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        QSignalSpy failed(&login, &OAuthLogin::failed);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());
        openRedirect("/kick/callback?code=x&state=abc");
        QVERIFY(failed.wait());
        QCOMPARE(failed.count(), 1);
    }

    void pollsALocalProxyWithoutListening() {
        qputenv("STREAMCHAT_PROXY_URL", proxy->url().toString().toUtf8());
        OAuthLogin login;
        QSignalSpy succeeded(&login, &OAuthLogin::succeeded);
        login.start(PlatformType::Kick);
        QVERIFY(succeeded.wait());
        QVERIFY(forwarded.isEmpty());
    }

    void cancelStopsListening() {
        OAuthLogin login;
        QSignalSpy browserRequired(&login, &OAuthLogin::browserRequired);
        QSignalSpy failed(&login, &OAuthLogin::failed);
        login.start(PlatformType::Kick);
        QVERIFY(browserRequired.wait());
        login.cancel();
        QVERIFY(failed.isEmpty());
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, redirectPort);
        QVERIFY(!socket.waitForConnected(500));
    }

    void reportsAnUnreachableProxy() {
        proxy.reset();
        OAuthLogin login;
        QSignalSpy failed(&login, &OAuthLogin::failed);
        login.start(PlatformType::Kick);
        QVERIFY(failed.wait());
    }
};
QTEST_GUILESS_MAIN(TestOAuthLogin)
#include "test_oauth_login.moc"
