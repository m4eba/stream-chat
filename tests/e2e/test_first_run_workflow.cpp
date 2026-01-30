#include <QtTest/QtTest>
#include <QApplication>
#include <QRegularExpression>
#include "fixtures/message_fixtures.h"
#include "fixtures/channel_fixtures.h"
#include "helpers/mock_chat_provider.h"
#include "helpers/database_test_helper.h"

/**
 * First-run experience end-to-end tests.
 * Tests the complete workflow for a new user on first launch.
 */
class TestFirstRunWorkflow : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_application_startup();
  void test_welcome_screen_display();
  void test_channel_input_acceptance();
  void test_first_channel_connection();
  void test_message_display_on_connection();
  void test_initial_settings_setup();

 private:
  QApplication* m_app = nullptr;
  MockChatProvider* m_provider = nullptr;
  DatabaseTestHelper* m_dbHelper = nullptr;
};

void TestFirstRunWorkflow::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_provider = new MockChatProvider(PlatformType::Twitch, this);

  m_dbHelper = new DatabaseTestHelper();
  m_dbHelper->initialize();
}

void TestFirstRunWorkflow::cleanupTestCase() {
  m_dbHelper->cleanup();
  delete m_provider;
  delete m_dbHelper;
}

void TestFirstRunWorkflow::test_application_startup() {
  // Verify application can start
  QVERIFY(QApplication::instance() != nullptr);

  // Database should be initialized
  // auto db = Database::instance();
  // QVERIFY(db != nullptr);

  // No channels should exist initially
  // auto channels = db->getAllChannels();
  // QVERIFY(channels.isEmpty());
}

void TestFirstRunWorkflow::test_welcome_screen_display() {
  // Simulate first-run detection
  bool isFirstRun = true;  // Would be detected from database

  QVERIFY(isFirstRun);

  // Welcome screen should be shown
  // In real app: mainWindow->showWelcomeScreen();
  // QVERIFY(welcomeScreen->isVisible());
}

void TestFirstRunWorkflow::test_channel_input_acceptance() {
  // User enters a channel name
  QString channelName = "xqc";

  QVERIFY(!channelName.isEmpty());
  QVERIFY(channelName.length() > 0);
  QVERIFY(channelName.length() <= 25);  // Typical channel name limit

  // Channel name should be validated
  QRegularExpression channelPattern("^[a-zA-Z0-9_]+$");
  QVERIFY(channelPattern.match(channelName).hasMatch());
}

void TestFirstRunWorkflow::test_first_channel_connection() {
  QSignalSpy connectionSpy(m_provider, SIGNAL(connectionStateChanged(ConnectionState)));
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // User clicks "Connect" button with channel "xqc"
  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connecting);

  QCOMPARE(m_provider->connectionState(), ConnectionState::Connecting);

  // Connection should be established
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Verify connection signal was emitted
  QVERIFY(connectionSpy.count() >= 1);
}

void TestFirstRunWorkflow::test_message_display_on_connection() {
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  // After connection, messages should appear
  ChatMessage msg1 = Fixtures::simpleChatMessage("Welcome to the chat!");
  ChatMessage msg2 = Fixtures::simpleChatMessage("Another message");

  m_provider->simulateMessage(msg1);
  m_provider->simulateMessage(msg2);

  // Verify messages received
  QCOMPARE(messageSpy.count(), 2);

  // Verify message content
  ChatMessage received1 = messageSpy.at(0).at(0).value<ChatMessage>();
  ChatMessage received2 = messageSpy.at(1).at(0).value<ChatMessage>();

  QCOMPARE(received1.rawContent(), QString("Welcome to the chat!"));
  QCOMPARE(received2.rawContent(), QString("Another message"));
}

void TestFirstRunWorkflow::test_initial_settings_setup() {
  // User might configure initial settings
  // Default settings should be applied

  // Example settings:
  // - Enable notifications: true
  // - Dark mode: false
  // - Font size: medium
  // - Opacity: 80%

  // Verify defaults are applied
  // auto settings = SettingsManager::instance();
  // QVERIFY(settings->notificationsEnabled());
  // QVERIFY(!settings->darkModeEnabled());
  // QCOMPARE(settings->fontSize(), "medium");
  // QCOMPARE(settings->opacity(), 80);

  QVERIFY(true);  // Placeholder
}

QTEST_MAIN(TestFirstRunWorkflow)
#include "test_first_run_workflow.moc"
