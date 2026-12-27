#include <QtTest>
#include <QClipboard>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "ui/add_account_dialog.h"

class TestAddAccount : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    QNetworkAccessManager browser;
    QList<QUrl> openedUrls;

    // What the proxy would send the browser to
    QUrl callback(const QString& query) const {
        const auto port = QJsonDocument::fromJson(app->httpBodies.value("/twitch/auth/url")).object()["app_port"].toInt();
        return QUrl(QString("http://127.0.0.1:%1/oauth?%2").arg(port).arg(query));
    }
    int visit(const QUrl& url) {
        QNetworkRequest request(url);
        auto* reply = browser.get(request);
        QSignalSpy finished(reply, &QNetworkReply::finished);
        if (!reply->isFinished() && !finished.wait()) return -1;
        reply->deleteLater();
        return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    }
    static void openPlatform(AddAccountDialog& dialog, int index) {
        dialog.show();
        QList<QPushButton*> platforms;
        for (auto* button : dialog.findChildren<QPushButton*>()) if (button->text().isEmpty()) platforms.append(button);
        platforms.at(index)->click();
    }
    static bool hasLabel(QWidget& widget, const QString& text) {
        for (auto* label : widget.findChildren<QLabel*>()) if (label->text().contains(text)) return true;
        return false;
    }

public slots:
    void openUrl(const QUrl& url) { openedUrls.append(url); }

private slots:
    void initTestCase() {
        app = std::make_unique<DesktopTestHarness>();
        browser.setProxy(QNetworkProxy::NoProxy);
        QDesktopServices::setUrlHandler("https", this, "openUrl");
    }
    void init() {
        openedUrls.clear();
        app->httpRequests.clear();
        app->httpBodies.clear();
        for (const QString platform : {"twitch", "kick"}) {
            app->files["/" + platform + "/auth/url"] = R"({"url": "https://login.example/", "state": "state-1"})";
            app->files["/" + platform + "/auth/token"] = R"({"access_token": "access", "refresh_token": "refresh",
                "expires_in": 7200, "user_id": "42", "login": "bob", "display_name": "Bob", "profile_image_url": ""})";
        }
    }
    void cleanup() { app->clear(); }
    void cleanupTestCase() {
        QDesktopServices::unsetUrlHandler("https");
        app.reset();
    }

    void theBrowserHandsTheLoginToTheApp() {
        AddAccountDialog dialog;
        QSignalSpy added(&dialog, &AddAccountDialog::accountAdded);
        openPlatform(dialog, 0);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls, QList<QUrl>{QUrl("https://login.example/")});

        // Other pages know neither the state nor get to end the login
        QCOMPARE(visit(callback("state=other&code=evil")), 404);
        QCOMPARE(visit(callback("code=evil")), 404);
        QVERIFY(!app->httpBodies.contains("/twitch/auth/token"));

        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_COMPARE(added.count(), 1);
        const auto body = QJsonDocument::fromJson(app->httpBodies.value("/twitch/auth/token")).object();
        QCOMPARE(body, (QJsonObject{{"state", "state-1"}, {"code", "one-time"}}));
        const auto accounts = AccountManager::instance()->getAllAccounts();
        QCOMPARE(accounts.size(), 1);
        QCOMPARE(accounts.first().platform, PlatformType::Twitch);
        QCOMPARE(accounts.first().username, QString("bob"));
        QCOMPARE(accounts.first().accessToken, QString("access"));
        QCOMPARE(accounts.first().refreshToken, QString("refresh"));
        QTRY_VERIFY(!dialog.isVisible());
    }
    void kickUsesItsOwnRoutes() {
        AddAccountDialog dialog;
        QSignalSpy added(&dialog, &AddAccountDialog::accountAdded);
        openPlatform(dialog, 1);
        DesktopTestHarness::button(&dialog, "Copy Authentication URL")->click();
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QString("https://login.example/"));
        QVERIFY(openedUrls.isEmpty());
        app->httpBodies["/twitch/auth/url"] = app->httpBodies.value("/kick/auth/url");
        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_COMPARE(added.count(), 1);
        QVERIFY(app->httpBodies.contains("/kick/auth/token"));
        QCOMPARE(AccountManager::instance()->getAllAccounts().first().platform, PlatformType::Kick);
    }
    void theUrlCanStillBeCopiedAfterTheBrowserOpened() {
        QGuiApplication::clipboard()->clear();
        AddAccountDialog dialog;
        openPlatform(dialog, 0);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        const QByteArray login = app->httpBodies.value("/twitch/auth/url");
        app->httpBodies.remove("/twitch/auth/url");
        DesktopTestHarness::button(&dialog, "Copy Authentication URL")->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("https://login.example/"));
        QVERIFY(!app->httpBodies.contains("/twitch/auth/url"));  // Still the same login
        app->httpBodies["/twitch/auth/url"] = login;
        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_COMPARE(AccountManager::instance()->getAllAccounts().size(), 1);
    }
    void reauthenticatingKeepsTheAccountAndUpdatesOpenChats() {
        const int id = app->addAccount("bob");
        app->files["/twitch/auth/token"].replace("\"42\"", "\"bob\"");
        AddAccountDialog dialog(AccountDao().getAccountById(id), nullptr);
        dialog.show();
        QVERIFY(!DesktopTestHarness::button(&dialog, "< Back")->isVisible());
        QSignalSpy authChanged(AccountManager::instance(), &AccountManager::authStateChanged);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_COMPARE(authChanged.count(), 1);
        const auto accounts = AccountManager::instance()->getAllAccounts();
        QCOMPARE(accounts.size(), 1);
        QCOMPARE(accounts.first().id, id);
        QCOMPARE(accounts.first().accessToken, QString("access"));
        QCOMPARE(accounts.first().color, QColor("#aabbcc"));
        QVERIFY(accounts.first().isActive);
        const auto auth = std::dynamic_pointer_cast<AuthenticatedAuthState>(
            AccountManager::instance()->getAuthState(PlatformType::Twitch));
        QVERIFY(auth);
        QCOMPARE(auth->accessToken(), QString("access"));
    }
    void reauthenticatingAsSomeoneElseChangesNothing() {
        const int id = app->addAccount("alice");
        AddAccountDialog dialog(AccountDao().getAccountById(id), nullptr);
        dialog.show();
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_VERIFY(hasLabel(dialog, "You signed in as bob instead of alice."));
        const auto accounts = AccountManager::instance()->getAllAccounts();
        QCOMPARE(accounts.size(), 1);
        QCOMPARE(accounts.first().accessToken, QString("local-fixture-token"));
        QVERIFY(DesktopTestHarness::button(&dialog, "Connect Account")->isEnabled());
    }
    void anAccountWithoutAUserNameShowsItsDisplayName() {
        AccountRecord account;
        account.id = 1;
        account.platform = PlatformType::Kick;
        account.displayName = "Carol";
        AddAccountDialog dialog(account, nullptr);
        QVERIFY(hasLabel(dialog, "Sign in as Carol again."));
    }
    void aDeclinedLoginCanBeTriedAgain() {
        AddAccountDialog dialog;
        openPlatform(dialog, 0);
        auto* connectButton = DesktopTestHarness::button(&dialog, "Connect Account");
        connectButton->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        QVERIFY(!connectButton->isEnabled());
        QCOMPARE(connectButton->text(), QString("Connecting..."));
        QCOMPARE(visit(callback("state=state-1&error=access_denied")), 200);
        QTRY_VERIFY(hasLabel(dialog, "The login was declined."));
        QVERIFY(connectButton->isEnabled());
        QCOMPARE(connectButton->text(), QString("Connect Account"));
        connectButton->click();
        QTRY_COMPARE(openedUrls.size(), 2);
        QVERIFY(AccountManager::instance()->getAllAccounts().isEmpty());
    }
    void aCodeTheProxyRejectsAddsNoAccount() {
        app->files["/twitch/auth/token"] = R"({"error": "INVALID_CODE"})";
        AddAccountDialog dialog;
        openPlatform(dialog, 0);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        QCOMPARE(visit(callback("state=state-1&code=old")), 200);
        QTRY_VERIFY(hasLabel(dialog, "Login failed."));
        QVERIFY(AccountManager::instance()->getAllAccounts().isEmpty());
    }
    void aLoginWithoutAUserAddsNoAccount() {
        app->files["/twitch/auth/token"] = R"({"access_token": "access", "user_id": "", "login": ""})";
        AddAccountDialog dialog;
        openPlatform(dialog, 0);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        QCOMPARE(visit(callback("state=state-1&code=one-time")), 200);
        QTRY_VERIFY(hasLabel(dialog, "Login failed."));
        QVERIFY(AccountManager::instance()->getAllAccounts().isEmpty());
    }
    void goingBackStopsListening() {
        AddAccountDialog dialog;
        openPlatform(dialog, 0);
        DesktopTestHarness::button(&dialog, "Connect Account")->click();
        QTRY_COMPARE(openedUrls.size(), 1);
        const QUrl url = callback("state=state-1&code=one-time");
        DesktopTestHarness::button(&dialog, "< Back")->click();
        QTRY_COMPARE(visit(url), 0);
        QVERIFY(!app->httpBodies.contains("/twitch/auth/token"));
    }
};

QTEST_MAIN(TestAddAccount)
#include "test_add_account.moc"
