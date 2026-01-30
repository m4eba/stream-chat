#include <QtTest/QtTest>
#include <QApplication>
#include "fixtures/message_fixtures.h"
#include "fixtures/channel_fixtures.h"
#include "helpers/mock_chat_provider.h"
#include "helpers/database_test_helper.h"

/**
 * End-to-end tests for channel connection workflow.
 * Tests complete user flows for connecting to channels on different platforms.
 */
class TestChannelConnectionWorkflow : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_twitch_channel_connection_flow();
  void test_kick_channel_connection_flow();
  void test_multiple_channel_connections();
  void test_channel_disconnection_and_cleanup();
  void test_connection_error_handling();
  void test_channel_message_isolation();

 private:
  QApplication* m_app = nullptr;
  MockChatProvider* m_provider = nullptr;
  DatabaseTestHelper* m_dbHelper = nullptr;
};

void TestChannelConnectionWorkflow::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_provider = new MockChatProvider(PlatformType::Twitch, this);

  m_dbHelper = new DatabaseTestHelper();
  m_dbHelper->initialize();
}

void TestChannelConnectionWorkflow::cleanupTestCase() {
  m_dbHelper->cleanup();
  delete m_provider;
  delete m_dbHelper;
}

void TestChannelConnectionWorkflow::test_twitch_channel_connection_flow() {
  // Setup signal spies
  QSignalSpy connectionSpy(m_provider,
                          SIGNAL(connectionStateChanged(ConnectionState)));
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // User initiates channel connection
  QVERIFY(!m_provider->isConnected());
  QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

  // Connect to channel
  m_provider->connectToChannel("xqc", "xqc");
  QVERIFY(m_provider->isConnected());

  // Simulate connection state changes
  m_provider->simulateConnectionStateChange(ConnectionState::Connecting);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connecting);

  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Verify connection signal emitted
  QVERIFY(connectionSpy.count() >= 1);

  // Simulate message reception
  ChatMessage msg1 = Fixtures::simpleChatMessage("Welcome to Twitch chat!");
  ChatMessage msg2 = Fixtures::messageWithBadges();

  m_provider->simulateMessage(msg1);
  m_provider->simulateMessage(msg2);

  // Verify messages received
  QCOMPARE(messageSpy.count(), 2);
  QVERIFY(messageSpy.at(0).at(0).value<ChatMessage>().isValid());
}

void TestChannelConnectionWorkflow::test_kick_channel_connection_flow() {
  // Setup for Kick platform
  MockChatProvider kickProvider(PlatformType::Kick, this);

  QSignalSpy connectionSpy(&kickProvider,
                           SIGNAL(connectionStateChanged(ConnectionState)));
  QSignalSpy messageSpy(&kickProvider, SIGNAL(messageReceived(ChatMessage)));

  // Connect to Kick channel
  kickProvider.connectToChannel("12345", "kickstreamer");

  // Simulate Kick connection flow
  kickProvider.simulateConnectionStateChange(ConnectionState::Connecting);
  kickProvider.simulateConnectionStateChange(ConnectionState::Connected);

  QCOMPARE(kickProvider.connectionState(), ConnectionState::Connected);

  // Verify connection signals
  QVERIFY(connectionSpy.count() >= 1);

  // Receive messages on Kick
  ChatMessage kickMsg = Fixtures::simpleChatMessage("Kick chat message");
  kickProvider.simulateMessage(kickMsg);

  QCOMPARE(messageSpy.count(), 1);
}

void TestChannelConnectionWorkflow::test_multiple_channel_connections() {
  // Simulate multiple channels (in real app, each would have own connection)
  MockChatProvider provider1(PlatformType::Twitch, this), provider2(PlatformType::Twitch, this);

  QSignalSpy spy1(&provider1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&provider2, SIGNAL(messageReceived(ChatMessage)));

  // Connect to multiple channels
  provider1.connectToChannel("xqc", "xqc");
  provider1.simulateConnectionStateChange(ConnectionState::Connected);

  provider2.connectToChannel("shroud", "shroud");
  provider2.simulateConnectionStateChange(ConnectionState::Connected);

  // Send messages to each channel independently
  ChatMessage msg1 = Fixtures::simpleChatMessage("Channel 1 message");
  ChatMessage msg2 = Fixtures::simpleChatMessage("Channel 2 message");

  provider1.simulateMessage(msg1);
  provider2.simulateMessage(msg2);

  // Verify message isolation
  QCOMPARE(spy1.count(), 1);
  QCOMPARE(spy2.count(), 1);

  ChatMessage received1 = spy1.at(0).at(0).value<ChatMessage>();
  ChatMessage received2 = spy2.at(0).at(0).value<ChatMessage>();

  QCOMPARE(received1.rawContent(), msg1.rawContent());
  QCOMPARE(received2.rawContent(), msg2.rawContent());
  QVERIFY(received1.rawContent() != received2.rawContent());
}

void TestChannelConnectionWorkflow::test_channel_disconnection_and_cleanup() {
  // Ensure we start in a disconnected state
  m_provider->disconnectFromChannel();
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);

  QSignalSpy connectionSpy(m_provider,
                          SIGNAL(connectionStateChanged(ConnectionState)));

  // Connect to channel
  m_provider->connectToChannel("test_channel", "test_channel");

  QVERIFY(m_provider->isConnected());

  // Disconnect from channel
  m_provider->disconnectFromChannel();
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);

  // Verify disconnection state
  QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);
  QVERIFY(!m_provider->isConnected());

  // Verify connection state changes were emitted
  QVERIFY(connectionSpy.count() >= 2);
}

void TestChannelConnectionWorkflow::test_connection_error_handling() {
  QSignalSpy connectionSpy(m_provider,
                          SIGNAL(connectionStateChanged(ConnectionState)));

  // Attempt to connect
  m_provider->connectToChannel("error_channel", "error_channel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connecting);

  // Simulate connection error
  m_provider->simulateConnectionStateChange(ConnectionState::Error);

  // Verify error state
  QCOMPARE(m_provider->connectionState(), ConnectionState::Error);

  // Verify recovery to disconnected
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

  // Should be able to retry
  m_provider->connectToChannel("error_channel", "error_channel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connecting);
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);
}

void TestChannelConnectionWorkflow::test_channel_message_isolation() {
  // Create two providers for message isolation test
  MockChatProvider provider1(PlatformType::Twitch, this), provider2(PlatformType::Twitch, this);

  QSignalSpy spy1(&provider1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&provider2, SIGNAL(messageReceived(ChatMessage)));

  // Connect both providers
  provider1.connectToChannel("channel1", "channel1");
  provider1.simulateConnectionStateChange(ConnectionState::Connected);

  provider2.connectToChannel("channel2", "channel2");
  provider2.simulateConnectionStateChange(ConnectionState::Connected);

  // Send 3 messages to each channel
  for (int i = 0; i < 3; ++i) {
    ChatMessage msg1 = Fixtures::simpleChatMessage(
        QString("Channel 1 message %1").arg(i + 1));
    ChatMessage msg2 = Fixtures::simpleChatMessage(
        QString("Channel 2 message %1").arg(i + 1));

    provider1.simulateMessage(msg1);
    provider2.simulateMessage(msg2);
  }

  // Verify isolation
  QCOMPARE(spy1.count(), 3);
  QCOMPARE(spy2.count(), 3);

  // Verify message content isolation
  for (int i = 0; i < 3; ++i) {
    ChatMessage msg1 = spy1.at(i).at(0).value<ChatMessage>();
    ChatMessage msg2 = spy2.at(i).at(0).value<ChatMessage>();

    QVERIFY(msg1.rawContent().contains("Channel 1"));
    QVERIFY(msg2.rawContent().contains("Channel 2"));
  }
}

QTEST_MAIN(TestChannelConnectionWorkflow)
#include "test_channel_connection_workflow.moc"
