#include <QtTest/QtTest>
#include "services/account_manager.h"
#include "helpers/database_test_helper.h"

class FakeAuthProvider : public AuthProvider {
    PlatformType m_platform;
public:
    QStringList refreshRequests;
    explicit FakeAuthProvider(PlatformType platform) : m_platform(platform) {}
    PlatformType platform() const override { return m_platform; }
    QUrl getAuthorizationUrl(const QString&) override { return {}; }
    void exchangeCodeForTokens(const QString&) override {}
    void refreshAccessToken(const QString& token) override { refreshRequests.append(token); }
    void validateToken(const QString&) override {}
    void revokeToken(const QString&) override {}
};

class TestAccountManager : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
    int addAccount(const QString& userId, bool expired) {
        AccountRecord account;
        account.userId = userId;
        account.username = "user" + userId;
        account.accessToken = "access" + userId;
        account.refreshToken = "refresh" + userId;
        account.expiresAt = QDateTime::currentDateTime().addSecs(expired ? -60 : 3600);
        return AccountDao().insertAccount(account);
    }
private slots:
    void init() { database.initialize(); database.reset(); }
    void cleanup() { database.cleanup(); }
    void serializesRefreshesAndKeepsAccountsSeparate() {
        const int first = addAccount("1", true);
        const int second = addAccount("2", true);
        AccountDao dao;
        QVERIFY(dao.setActiveAccount(PlatformType::Twitch, second));
        auto* twitch = new FakeAuthProvider(PlatformType::Twitch);
        AccountManager manager(new AccountDao(), twitch, new FakeAuthProvider(PlatformType::Kick));
        QCOMPARE(twitch->refreshRequests, QStringList{"refresh1"});
        twitch->tokenRefreshed("new-first", "", QDateTime::currentDateTime().addSecs(3600));
        QCOMPARE(dao.getAccountById(first).accessToken, QString("new-first"));
        QCOMPARE(dao.getAccountById(first).refreshToken, QString("refresh1"));
        const auto active = std::dynamic_pointer_cast<AuthenticatedAuthState>(manager.getAuthState(PlatformType::Twitch));
        QCOMPARE(active->accessToken(), QString("access2"));
        QCOMPARE(twitch->refreshRequests, QStringList({"refresh1", "refresh2"}));
        twitch->tokenRefreshed("new-second", "new-refresh2", QDateTime::currentDateTime().addSecs(3600));
        const auto refreshed = std::dynamic_pointer_cast<AuthenticatedAuthState>(manager.getAuthState(PlatformType::Twitch));
        QCOMPARE(refreshed->accessToken(), QString("new-second"));
        QCOMPARE(dao.getAccountById(second).refreshToken, QString("new-refresh2"));
    }
    void failedRefreshDoesNotBlockOtherAccounts() {
        addAccount("1", true);
        const int second = addAccount("2", true);
        auto* twitch = new FakeAuthProvider(PlatformType::Twitch);
        AccountManager manager(new AccountDao(), twitch, new FakeAuthProvider(PlatformType::Kick));
        twitch->errorOccurred("synthetic failure");
        QCOMPARE(twitch->refreshRequests, QStringList({"refresh1", "refresh2"}));
        twitch->tokenRefreshed("new-second", "new-refresh2", QDateTime::currentDateTime().addSecs(3600));
        QCOMPARE(AccountDao().getAccountById(second).accessToken, QString("new-second"));
    }
    void onlyRejectedLoginsAreExpired() {
        const int first = addAccount("1", true);
        const int second = addAccount("2", true);
        auto* twitch = new FakeAuthProvider(PlatformType::Twitch);
        AccountManager manager(new AccountDao(), twitch, new FakeAuthProvider(PlatformType::Kick));
        QSignalSpy changed(&manager, &AccountManager::authStateChanged);
        twitch->refreshRejected();
        twitch->errorOccurred("rejected");
        QCOMPARE(changed.count(), 1);
        twitch->errorOccurred("no network");
        QVERIFY(manager.isLoginExpired(first));
        QVERIFY(!manager.isLoginExpired(second));

        auto account = AccountDao().getAccountById(first);
        account.accessToken = "signed in again";
        QVERIFY(manager.saveAccount(account));
        QVERIFY(!manager.isLoginExpired(first));
    }
    void changingActiveAccountDuringRefreshPreservesIdentity() {
        addAccount("1", true);
        const int second = addAccount("2", false);
        auto* twitch = new FakeAuthProvider(PlatformType::Twitch);
        AccountManager manager(new AccountDao(), twitch, new FakeAuthProvider(PlatformType::Kick));
        QVERIFY(manager.setActiveAccount(PlatformType::Twitch, second));
        twitch->tokenRefreshed("new-first", "new-refresh1", QDateTime::currentDateTime().addSecs(3600));
        const auto active = std::dynamic_pointer_cast<AuthenticatedAuthState>(manager.getAuthState(PlatformType::Twitch));
        QCOMPARE(active->userId(), QString("2"));
        QCOMPARE(active->accessToken(), QString("access2"));
    }
};
QTEST_GUILESS_MAIN(TestAccountManager)
#include "test_account_manager.moc"
