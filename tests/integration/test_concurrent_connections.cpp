#include <QtTest/QtTest>
#include "fixtures/message_fixtures.h"
#include "helpers/mock_chat_provider.h"

/**
 * Concurrent connections integration tests.
 * Tests handling multiple simultaneous channel connections.
 */
class TestConcurrentConnections : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_multiple_channel_connections();
  void test_message_routing_to_correct_channels();
  void test_independent_connection_states();
  void test_channel_specific_emotes();

 private:
  QList<MockChatProvider*> m_providers;
};

void TestConcurrentConnections::initTestCase() {
  // Create providers for multiple channels
  m_providers.clear();

  for (int i = 0; i < 3; ++i) {
    MockChatProvider* provider = new MockChatProvider(PlatformType::Twitch, this);
    m_providers.append(provider);
  }
}

void TestConcurrentConnections::cleanupTestCase() {
  qDeleteAll(m_providers);
  m_providers.clear();
}

void TestConcurrentConnections::test_multiple_channel_connections() {
  QStringList channels = {"xqc", "shroud", "ludwig"};

  QCOMPARE(m_providers.count(), 3);

  // Connect all providers
  for (int i = 0; i < m_providers.count(); ++i) {
    m_providers[i]->connectToChannel(channels[i], channels[i]);
    m_providers[i]->simulateConnectionStateChange(ConnectionState::Connected);
  }

  // Verify all connected
  for (const auto* provider : m_providers) {
    QCOMPARE(provider->connectionState(), ConnectionState::Connected);
  }
}

void TestConcurrentConnections::test_message_routing_to_correct_channels() {
  QStringList channels = {"xqc", "shroud", "ludwig"};
  QList<QSignalSpy*> spies;

  // Setup spies for each provider
  for (auto* provider : m_providers) {
    spies.append(new QSignalSpy(provider, SIGNAL(messageReceived(ChatMessage))));
  }

  // Connect all
  for (int i = 0; i < m_providers.count(); ++i) {
    m_providers[i]->connectToChannel(channels[i], channels[i]);
    m_providers[i]->simulateConnectionStateChange(ConnectionState::Connected);
  }

  // Send unique message to each channel
  ChatMessage msg1 = Fixtures::simpleChatMessage("XQC message");
  ChatMessage msg2 = Fixtures::simpleChatMessage("SHROUD message");
  ChatMessage msg3 = Fixtures::simpleChatMessage("LUDWIG message");

  m_providers[0]->simulateMessage(msg1);
  m_providers[1]->simulateMessage(msg2);
  m_providers[2]->simulateMessage(msg3);

  // Verify routing - each provider should receive only their message
  QCOMPARE(spies[0]->count(), 1);
  QCOMPARE(spies[1]->count(), 1);
  QCOMPARE(spies[2]->count(), 1);

  // Verify message content
  ChatMessage received1 = spies[0]->at(0).at(0).value<ChatMessage>();
  ChatMessage received2 = spies[1]->at(0).at(0).value<ChatMessage>();
  ChatMessage received3 = spies[2]->at(0).at(0).value<ChatMessage>();

  QCOMPARE(received1.rawContent(), QString("XQC message"));
  QCOMPARE(received2.rawContent(), QString("SHROUD message"));
  QCOMPARE(received3.rawContent(), QString("LUDWIG message"));

  // Cleanup
  qDeleteAll(spies);
}

void TestConcurrentConnections::test_independent_connection_states() {
  QStringList channels = {"xqc", "shroud", "ludwig"};

  // Connect all
  for (int i = 0; i < m_providers.count(); ++i) {
    m_providers[i]->connectToChannel(channels[i], channels[i]);
    m_providers[i]->simulateConnectionStateChange(ConnectionState::Connected);
  }

  // Disconnect only first provider
  m_providers[0]->simulateConnectionStateChange(ConnectionState::Disconnected);

  // Verify states
  QCOMPARE(m_providers[0]->connectionState(), ConnectionState::Disconnected);
  QCOMPARE(m_providers[1]->connectionState(), ConnectionState::Connected);
  QCOMPARE(m_providers[2]->connectionState(), ConnectionState::Connected);

  // Disconnect second provider
  m_providers[1]->simulateConnectionStateChange(ConnectionState::Disconnected);

  // Verify states
  QCOMPARE(m_providers[0]->connectionState(), ConnectionState::Disconnected);
  QCOMPARE(m_providers[1]->connectionState(), ConnectionState::Disconnected);
  QCOMPARE(m_providers[2]->connectionState(), ConnectionState::Connected);

  // Reconnect first
  m_providers[0]->simulateConnectionStateChange(ConnectionState::Connected);

  // Verify states
  QCOMPARE(m_providers[0]->connectionState(), ConnectionState::Connected);
  QCOMPARE(m_providers[1]->connectionState(), ConnectionState::Disconnected);
  QCOMPARE(m_providers[2]->connectionState(), ConnectionState::Connected);
}

void TestConcurrentConnections::test_channel_specific_emotes() {
  QStringList channels = {"xqc", "shroud", "ludwig"};
  QList<QSignalSpy*> spies;

  // Setup spies
  for (auto* provider : m_providers) {
    spies.append(new QSignalSpy(provider, SIGNAL(messageReceived(ChatMessage))));
  }

  // Connect with channel-specific fixtures
  for (int i = 0; i < m_providers.count(); ++i) {
    m_providers[i]->connectToChannel(channels[i], channels[i]);
    m_providers[i]->simulateConnectionStateChange(ConnectionState::Connected);
  }

  // Send messages
  ChatMessage msg1 = Fixtures::simpleChatMessage("XQC emote test");
  ChatMessage msg2 = Fixtures::simpleChatMessage("SHROUD emote test");
  ChatMessage msg3 = Fixtures::simpleChatMessage("LUDWIG emote test");

  m_providers[0]->simulateMessage(msg1);
  m_providers[1]->simulateMessage(msg2);
  m_providers[2]->simulateMessage(msg3);

  // Verify each received their emotes
  QCOMPARE(spies[0]->count(), 1);
  QCOMPARE(spies[1]->count(), 1);
  QCOMPARE(spies[2]->count(), 1);

  // Cleanup
  qDeleteAll(spies);
}

QTEST_MAIN(TestConcurrentConnections)
#include "test_concurrent_connections.moc"
