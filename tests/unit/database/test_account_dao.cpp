#include <QtTest/QtTest>
#include "database/account_dao.h"
#include "helpers/database_test_helper.h"

class TestAccountDAO : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
    AccountRecord account(PlatformType platform = PlatformType::Twitch) {
        AccountRecord record;
        record.platform = platform;
        record.userId = "123";
        record.username = "example";
        record.displayName = "Example";
        record.accessToken = "test-access";
        record.refreshToken = "test-refresh";
        record.expiresAt = QDateTime::currentDateTime().addSecs(3600);
        return record;
    }
private slots:
    void init() { database.initialize(); database.reset(); }
    void cleanup() { database.cleanup(); }
    void roundTrip() {
        AccountDao dao;
        const int id = dao.insertAccount(account());
        QVERIFY(id > 0);
        const auto restored = dao.getAccountById(id);
        QCOMPARE(restored.username, QString("example"));
        QCOMPARE(restored.accessToken, QString("test-access"));
        QCOMPARE(restored.platform, PlatformType::Twitch);
        QCOMPARE(dao.getAccountByUserId(PlatformType::Twitch, "123").id, id);
        QVERIFY(dao.deleteAccount(id));
        QCOMPARE(dao.getAccountById(id).id, 0);
    }
    void platformScopedUniqueness() {
        AccountDao dao;
        QVERIFY(dao.insertAccount(account()) > 0);
        QVERIFY(dao.insertAccount(account(PlatformType::Kick)) > 0);
        QVERIFY(dao.insertAccount(account()) <= 0);
        QCOMPARE(dao.getAllAccounts().size(), 2);
    }
    void preventsCrossPlatformActivation() {
        AccountDao dao;
        const int twitch = dao.insertAccount(account());
        const int kick = dao.insertAccount(account(PlatformType::Kick));
        QVERIFY(dao.setActiveAccount(PlatformType::Twitch, twitch));
        QVERIFY(!dao.setActiveAccount(PlatformType::Twitch, kick));
        QCOMPARE(dao.getActiveAccount(PlatformType::Twitch).id, twitch);
        QVERIFY(!dao.setActiveAccount(PlatformType::Twitch, 99999));
        QCOMPARE(dao.getActiveAccount(PlatformType::Twitch).id, twitch);
        QVERIFY(dao.setActiveAccount(PlatformType::Twitch, 0));
        QCOMPARE(dao.getActiveAccount(PlatformType::Twitch).id, 0);
    }
    void kickSessionsGoWithTheirAccount() {
        AccountDao dao;
        const int id = dao.insertAccount(account(PlatformType::Kick));
        QVERIFY(dao.kickSession(id).isEmpty());
        QVERIFY(dao.setKickSession(id, "old"));
        QVERIFY(dao.setKickSession(id, "new"));
        QCOMPARE(dao.kickSession(id), QString("new"));
        QVERIFY(dao.updateAccount(dao.getAccountById(id)));
        QCOMPARE(dao.kickSession(id), QString("new"));
        QVERIFY(dao.deleteAccount(id));
        QVERIFY(dao.kickSession(id).isEmpty());
        QVERIFY(!dao.setKickSession(id, "orphan"));
    }
    void refreshTokens() {
        AccountDao dao;
        const int id = dao.insertAccount(account());
        const auto expiry = QDateTime::fromSecsSinceEpoch(1900000000);
        QVERIFY(dao.updateTokens(id, "new-access", "new-refresh", expiry));
        const auto restored = dao.getAccountById(id);
        QCOMPARE(restored.accessToken, QString("new-access"));
        QCOMPARE(restored.refreshToken, QString("new-refresh"));
        QCOMPARE(restored.expiresAt, expiry);
    }
    void profileImageUpdateKeepsTheTokens() {
        AccountDao dao;
        const int id = dao.insertAccount(account());
        QSignalSpy changed(&dao, &AccountDao::accountsChanged);
        QVERIFY(dao.setProfileImageUrl(id, QUrl("https://example.test/me.png")));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(dao.getAccountById(id).profileImageUrl, QUrl("https://example.test/me.png"));
        QCOMPARE(dao.getAccountById(id).accessToken, QString("test-access"));
    }
};
QTEST_GUILESS_MAIN(TestAccountDAO)
#include "test_account_dao.moc"
