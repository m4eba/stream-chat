#include <QtTest/QtTest>
#include <QEventLoop>
#include <QTimer>
#include "fixtures/message_fixtures.h"
#include "fixtures/emote_fixtures.h"
#include "helpers/mock_chat_provider.h"

/**
 * Multi-platform integration tests.
 * Tests simultaneous message reception from multiple platforms.
 */
class TestMultiPlatformIntegration : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_simultaneous_twitch_and_kick_messages();
  void test_message_ordering_across_platforms();
  void test_platform_specific_features();
  void test_connection_state_synchronization();

 private:
  MockChatProvider* m_twitchProvider = nullptr;
  MockChatProvider* m_kickProvider = nullptr;
};

void TestMultiPlatformIntegration::initTestCase() {
  m_twitchProvider = new MockChatProvider(PlatformType::Twitch, this);
  m_kickProvider = new MockChatProvider(PlatformType::Kick, this);
}

void TestMultiPlatformIntegration::cleanupTestCase() {
  delete m_twitchProvider;
  delete m_kickProvider;
}

void TestMultiPlatformIntegration::test_simultaneous_twitch_and_kick_messages() {
  QSignalSpy twitchSpy(m_twitchProvider, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy kickSpy(m_kickProvider, SIGNAL(messageReceived(ChatMessage)));

  // Simulate connecting both
  m_twitchProvider->connectToChannel("xqc", "xqc");
  m_kickProvider->connectToChannel("adin", "adin");

  // Send messages from both platforms
  ChatMessage twitchMsg = Fixtures::simpleChatMessage("Hello from Twitch");
  ChatMessage kickMsg = Fixtures::simpleChatMessage("Hello from Kick");

  m_twitchProvider->simulateMessage(twitchMsg);
  m_kickProvider->simulateMessage(kickMsg);

  // Verify both received
  QCOMPARE(twitchSpy.count(), 1);
  QCOMPARE(kickSpy.count(), 1);

  // Verify messages are different objects
  ChatMessage receivedTwitch = twitchSpy.at(0).at(0).value<ChatMessage>();
  ChatMessage receivedKick = kickSpy.at(0).at(0).value<ChatMessage>();

  QCOMPARE(receivedTwitch.rawContent(), QString("Hello from Twitch"));
  QCOMPARE(receivedKick.rawContent(), QString("Hello from Kick"));
}

void TestMultiPlatformIntegration::test_message_ordering_across_platforms() {
  QSignalSpy twitchSpy(m_twitchProvider, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy kickSpy(m_kickProvider, SIGNAL(messageReceived(ChatMessage)));

  m_twitchProvider->connectToChannel("xqc", "xqc");
  m_kickProvider->connectToChannel("adin", "adin");

  // Send in specific order
  ChatMessage msg1 = Fixtures::simpleChatMessage("Message 1");
  ChatMessage msg2 = Fixtures::simpleChatMessage("Message 2");
  ChatMessage msg3 = Fixtures::simpleChatMessage("Message 3");

  m_twitchProvider->simulateMessage(msg1);
  m_kickProvider->simulateMessage(msg2);
  m_twitchProvider->simulateMessage(msg3);

  QCOMPARE(twitchSpy.count(), 2);
  QCOMPARE(kickSpy.count(), 1);

  // Verify order is preserved per platform
  ChatMessage t1 = twitchSpy.at(0).at(0).value<ChatMessage>();
  ChatMessage t2 = twitchSpy.at(1).at(0).value<ChatMessage>();
  ChatMessage k1 = kickSpy.at(0).at(0).value<ChatMessage>();

  QCOMPARE(t1.rawContent(), QString("Message 1"));
  QCOMPARE(t2.rawContent(), QString("Message 3"));
  QCOMPARE(k1.rawContent(), QString("Message 2"));
}

void TestMultiPlatformIntegration::test_platform_specific_features() {
  QSignalSpy twitchSpy(m_twitchProvider, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy kickSpy(m_kickProvider, SIGNAL(messageReceived(ChatMessage)));

  m_twitchProvider->connectToChannel("xqc", "xqc");
  m_kickProvider->connectToChannel("adin", "adin");

  // Test Twitch-specific: badges
  ChatMessage twitchMsg = Fixtures::messageWithBadges();
  m_twitchProvider->simulateMessage(twitchMsg);

  // Test Kick-specific: (no specific feature in current fixtures)
  ChatMessage kickMsg = Fixtures::simpleChatMessage("Kick message");
  m_kickProvider->simulateMessage(kickMsg);

  QCOMPARE(twitchSpy.count(), 1);
  QCOMPARE(kickSpy.count(), 1);

  ChatMessage receivedTwitch = twitchSpy.at(0).at(0).value<ChatMessage>();
  QVERIFY(receivedTwitch.isValid());
}

void TestMultiPlatformIntegration::test_connection_state_synchronization() {
  QSignalSpy twitchConnected(m_twitchProvider, SIGNAL(connectionStateChanged(ConnectionState)));
  QSignalSpy kickConnected(m_kickProvider, SIGNAL(connectionStateChanged(ConnectionState)));

  // Connect both
  m_twitchProvider->connectToChannel("xqc", "xqc");
  m_kickProvider->connectToChannel("adin", "adin");

  // Simulate state changes
  m_twitchProvider->simulateConnectionStateChange(ConnectionState::Connected);
  m_kickProvider->simulateConnectionStateChange(ConnectionState::Connected);

  // Verify both report connected
  QCOMPARE(m_twitchProvider->connectionState(), ConnectionState::Connected);
  QCOMPARE(m_kickProvider->connectionState(), ConnectionState::Connected);

  // Simulate disconnect
  m_twitchProvider->simulateConnectionStateChange(ConnectionState::Disconnected);
  m_kickProvider->simulateConnectionStateChange(ConnectionState::Disconnected);

  QCOMPARE(m_twitchProvider->connectionState(), ConnectionState::Disconnected);
  QCOMPARE(m_kickProvider->connectionState(), ConnectionState::Disconnected);
}

QTEST_MAIN(TestMultiPlatformIntegration)
#include "test_multi_platform_integration.moc"
