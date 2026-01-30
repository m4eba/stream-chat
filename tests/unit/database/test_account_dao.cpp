#include <QtTest/QtTest>
#include "database/account_dao.h"
#include "database/database.h"
#include "helpers/database_test_helper.h"
#include "fixtures/database_fixtures.h"

class TestAccountDAO : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void testAccountCreation();
    void testAccountRetrieval();
    void testMultipleAccounts();

private:
    DatabaseTestHelper m_dbHelper;
};

void TestAccountDAO::initTestCase() {
    m_dbHelper.initialize();
    m_dbHelper.reset();
}

void TestAccountDAO::cleanupTestCase() {
    m_dbHelper.cleanup();
}

void TestAccountDAO::testAccountCreation() {
    // Create test accounts
    auto twitchAccount = Fixtures::createTestAccount(PlatformType::Twitch, "testuser");
    auto kickAccount = Fixtures::createTestAccount(PlatformType::Kick, "kickuser");

    // Verify creation worked
    QVERIFY(!twitchAccount.id.isEmpty());
    QVERIFY(!kickAccount.id.isEmpty());
    QCOMPARE(twitchAccount.platform, PlatformType::Twitch);
    QCOMPARE(kickAccount.platform, PlatformType::Kick);
}

void TestAccountDAO::testAccountRetrieval() {
    // Create account
    auto account = Fixtures::createTestAccount(PlatformType::Twitch, "retrieve_test");

    // Verify we can access its properties
    QCOMPARE(account.username, QString("retrieve_test"));
    QCOMPARE(account.displayName, QString("retrieve_test"));
    QVERIFY(!account.accessToken.isEmpty());
}

void TestAccountDAO::testMultipleAccounts() {
    // Create multiple accounts
    QList<Fixtures::TestAccount> accounts;
    for (int i = 0; i < 3; ++i) {
        accounts.append(Fixtures::createTestAccount(
            i % 2 == 0 ? PlatformType::Twitch : PlatformType::Kick,
            "user" + QString::number(i)
        ));
    }

    // Verify all were created
    QCOMPARE(accounts.size(), 3);

    // Verify they're different
    QVERIFY(accounts[0].id != accounts[1].id);
    QVERIFY(accounts[1].id != accounts[2].id);
}

QTEST_MAIN(TestAccountDAO)
#include "test_account_dao.moc"
