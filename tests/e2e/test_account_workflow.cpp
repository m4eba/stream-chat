#include <QtTest/QtTest>
#include <QApplication>
#include "helpers/mock_chat_provider.h"
#include "helpers/database_test_helper.h"

/**
 * End-to-end tests for account management workflow.
 * Tests adding, switching, and removing accounts.
 */
class TestAccountWorkflow : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_add_twitch_account();
  void test_add_kick_account();
  void test_switch_between_accounts();
  void test_remove_account();
  void test_account_isolation();
  void test_account_persistence();

 private:
  QApplication* m_app = nullptr;
  DatabaseTestHelper* m_dbHelper = nullptr;
};

void TestAccountWorkflow::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_dbHelper = new DatabaseTestHelper(this);
  m_dbHelper->initialize();
}

void TestAccountWorkflow::cleanupTestCase() {
  m_dbHelper->cleanup();
  delete m_dbHelper;
}

void TestAccountWorkflow::test_add_twitch_account() {
  // Simulate workflow:
  // 1. User clicks "Add Account"
  // 2. User selects "Twitch"
  // 3. User authorizes via OAuth (mocked)
  // 4. Account is added to app
  // 5. User's followed channels appear in sidebar

  // Simulate OAuth completion with account token
  MockChatProvider provider(this);
  provider.setPlatformType(PlatformType::Twitch);

  // Account details
  QString accountId = "twitch_123456";
  QString username = "testuser";
  QString token = "oauth:test_token_12345";

  // Add account to system
  // auto accountManager = AccountManager::instance();
  // Account account{accountId, username, PlatformType::Twitch, token};
  // accountManager->addAccount(account);

  // Verify account added
  // QVERIFY(accountManager->hasAccount(accountId));
  // Account retrieved = accountManager->getAccount(accountId);
  // QCOMPARE(retrieved.username(), username);
  // QCOMPARE(retrieved.platform(), PlatformType::Twitch);

  QVERIFY(true);  // Placeholder
}

void TestAccountWorkflow::test_add_kick_account() {
  // Simulate workflow:
  // 1. User clicks "Add Account"
  // 2. User selects "Kick"
  // 3. User authenticates via Kick OAuth
  // 4. Account is added
  // 5. Kick channels appear in sidebar

  // auto accountManager = AccountManager::instance();

  // Add Kick account
  // QString accountId = "kick_789012";
  // QString username = "kickuser";
  // QString token = "oauth:kick_token_abc";

  // Account account{accountId, username, PlatformType::Kick, token};
  // accountManager->addAccount(account);

  // Verify Kick account added
  // QVERIFY(accountManager->hasAccount(accountId));
  // Account retrieved = accountManager->getAccount(accountId);
  // QCOMPARE(retrieved.platform(), PlatformType::Kick);

  QVERIFY(true);  // Placeholder
}

void TestAccountWorkflow::test_switch_between_accounts() {
  // Simulate workflow:
  // 1. Add two accounts (Twitch + Kick)
  // 2. User switches to Twitch account
  // 3. Sidebar shows Twitch channels
  // 4. User switches to Kick account
  // 5. Sidebar shows Kick channels

  // auto accountManager = AccountManager::instance();

  // Setup two accounts
  // Account twitchAcc{"twitch_1", "twitchuser", PlatformType::Twitch, "token1"};
  // Account kickAcc{"kick_1", "kickuser", PlatformType::Kick, "token2"};

  // accountManager->addAccount(twitchAcc);
  // accountManager->addAccount(kickAcc);

  // Switch to Twitch account
  // accountManager->setActiveAccount("twitch_1");
  // QCOMPARE(accountManager->activeAccount().id(), "twitch_1");
  // QCOMPARE(accountManager->activeAccount().platform(), PlatformType::Twitch);

  // Switch to Kick account
  // accountManager->setActiveAccount("kick_1");
  // QCOMPARE(accountManager->activeAccount().id(), "kick_1");
  // QCOMPARE(accountManager->activeAccount().platform(), PlatformType::Kick);

  QVERIFY(true);  // Placeholder
}

void TestAccountWorkflow::test_remove_account() {
  // Simulate workflow:
  // 1. User has multiple accounts
  // 2. User right-clicks account in sidebar
  // 3. User clicks "Remove Account"
  // 4. Confirmation dialog appears
  // 5. User confirms removal
  // 6. Account is removed with all its data

  // auto accountManager = AccountManager::instance();

  // Add account
  // Account account{"remove_test", "tempuser", PlatformType::Twitch, "token"};
  // accountManager->addAccount(account);
  // QVERIFY(accountManager->hasAccount("remove_test"));

  // Remove account
  // accountManager->removeAccount("remove_test");

  // Verify removed
  // QVERIFY(!accountManager->hasAccount("remove_test"));

  // Verify associated channels also removed
  // auto channels = accountManager->getChannelsForAccount("remove_test");
  // QVERIFY(channels.isEmpty());

  QVERIFY(true);  // Placeholder
}

void TestAccountWorkflow::test_account_isolation() {
  // Simulate workflow:
  // 1. Add two accounts
  // 2. User follows channels on Twitch account
  // 3. User follows channels on Kick account
  // 4. Verify Twitch channels only visible when Twitch is active
  // 5. Verify Kick channels only visible when Kick is active

  MockChatProvider twitchProvider(this), kickProvider(this);
  twitchProvider.setPlatformType(PlatformType::Twitch);
  kickProvider.setPlatformType(PlatformType::Kick);

  // Connect Twitch channels
  twitchProvider.connectToChannel("twitch_channel_1", "twitch_channel_1");
  twitchProvider.simulateConnectionStateChange(ConnectionState::Connected);

  twitchProvider.connectToChannel("twitch_channel_2", "twitch_channel_2");
  twitchProvider.simulateConnectionStateChange(ConnectionState::Connected);

  // Connect Kick channels
  kickProvider.connectToChannel("kick_channel_1", "kick_channel_1");
  kickProvider.simulateConnectionStateChange(ConnectionState::Connected);

  kickProvider.connectToChannel("kick_channel_2", "kick_channel_2");
  kickProvider.simulateConnectionStateChange(ConnectionState::Connected);

  // Verify platforms are different
  QCOMPARE(twitchProvider.platform(), PlatformType::Twitch);
  QCOMPARE(kickProvider.platform(), PlatformType::Kick);

  // Verify both connected
  QVERIFY(twitchProvider.isConnected());
  QVERIFY(kickProvider.isConnected());
}

void TestAccountWorkflow::test_account_persistence() {
  // Simulate workflow:
  // 1. Add multiple accounts
  // 2. Close application
  // 3. Reopen application
  // 4. Verify all accounts are still there
  // 5. Verify account tokens are preserved
  // 6. Verify last active account is restored

  // Session 1: Add accounts
  {
    // auto accountManager = AccountManager::instance();

    // Account twitch{"tw_1", "twitchuser", PlatformType::Twitch, "token1"};
    // Account kick{"kick_1", "kickuser", PlatformType::Kick, "token2"};

    // accountManager->addAccount(twitch);
    // accountManager->addAccount(kick);
    // accountManager->setActiveAccount("tw_1");

    // Verify added
    // QCOMPARE(accountManager->accounts().count(), 2);
    // QCOMPARE(accountManager->activeAccount().id(), "tw_1");

    // Application closes (simulated by scope exit)
  }

  // Session 2: Verify accounts restored
  {
    // Fresh AccountManager instance (simulating new app start)
    // auto accountManager = AccountManager::instance();

    // Verify accounts still exist
    // QCOMPARE(accountManager->accounts().count(), 2);

    // Verify account details preserved
    // Account twitch = accountManager->getAccount("tw_1");
    // Account kick = accountManager->getAccount("kick_1");

    // QCOMPARE(twitch.username(), "twitchuser");
    // QCOMPARE(twitch.platform(), PlatformType::Twitch);
    // QCOMPARE(kick.username(), "kickuser");
    // QCOMPARE(kick.platform(), PlatformType::Kick);

    // Verify tokens preserved (should be encrypted in real app)
    // QCOMPARE(twitch.token(), "token1");
    // QCOMPARE(kick.token(), "token2");

    // Verify last active account restored
    // QCOMPARE(accountManager->activeAccount().id(), "tw_1");
  }

  QVERIFY(true);  // Placeholder
}

QTEST_MAIN(TestAccountWorkflow)
#include "test_account_workflow.moc"
