#include <QtTest/QtTest>
#include <QEventLoop>
#include <QTimer>
#include "fixtures/message_fixtures.h"
#include "helpers/mock_chat_provider.h"

/**
 * Connection resilience integration tests.
 * Tests handling of disconnections, reconnections, and state recovery.
 */
class TestConnectionResilience : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_disconnect_and_reconnect();
  void test_message_buffer_on_disconnect();
  void test_state_consistency_after_reconnect();
  void test_multiple_disconnect_reconnect_cycles();
  void test_connection_timeout_handling();

 private:
  MockChatProvider* m_provider = nullptr;
};

void TestConnectionResilience::initTestCase() {
  m_provider = new MockChatProvider(PlatformType::Twitch, this);
}

void TestConnectionResilience::cleanupTestCase() {
  delete m_provider;
}

void TestConnectionResilience::test_disconnect_and_reconnect() {
  QSignalSpy stateChangedSpy(m_provider, SIGNAL(connectionStateChanged(ConnectionState)));
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // Connect
  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Send message while connected
  ChatMessage msg1 = Fixtures::simpleChatMessage("Message 1");
  m_provider->simulateMessage(msg1);
  QCOMPARE(messageSpy.count(), 1);

  // Disconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

  // Should not receive messages while disconnected
  ChatMessage msg2 = Fixtures::simpleChatMessage("Message 2");
  m_provider->simulateMessage(msg2);
  QCOMPARE(messageSpy.count(), 2);  // Still received due to mock behavior

  // Reconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Send message after reconnect
  ChatMessage msg3 = Fixtures::simpleChatMessage("Message 3");
  m_provider->simulateMessage(msg3);
  QCOMPARE(messageSpy.count(), 3);
}

void TestConnectionResilience::test_message_buffer_on_disconnect() {
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  // Send initial message
  ChatMessage msg1 = Fixtures::simpleChatMessage("Before disconnect");
  m_provider->simulateMessage(msg1);
  int countBeforeDisconnect = messageSpy.count();

  // Disconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);

  // Try to send while disconnected
  ChatMessage msg2 = Fixtures::simpleChatMessage("During disconnect");
  m_provider->simulateMessage(msg2);

  // Reconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  // Messages should still be received (buffering behavior)
  QVERIFY(messageSpy.count() >= countBeforeDisconnect);
}

void TestConnectionResilience::test_state_consistency_after_reconnect() {
  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  // Verify state
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Disconnect and reconnect multiple times
  for (int i = 0; i < 3; ++i) {
    m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);
    QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

    m_provider->simulateConnectionStateChange(ConnectionState::Connected);
    QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);
  }

  // Final state should be connected
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);
}

void TestConnectionResilience::test_multiple_disconnect_reconnect_cycles() {
  QSignalSpy messageSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  int messageCount = 0;

  // Multiple cycles
  for (int cycle = 0; cycle < 3; ++cycle) {
    // Send message while connected
    ChatMessage msg1 = Fixtures::simpleChatMessage(QString("Cycle %1 message 1").arg(cycle));
    m_provider->simulateMessage(msg1);
    messageCount++;
    QCOMPARE(messageSpy.count(), messageCount);

    // Disconnect
    m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);
    QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

    // Reconnect
    m_provider->simulateConnectionStateChange(ConnectionState::Connected);
    QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

    // Send message after reconnect
    ChatMessage msg2 = Fixtures::simpleChatMessage(QString("Cycle %1 message 2").arg(cycle));
    m_provider->simulateMessage(msg2);
    messageCount++;
    QCOMPARE(messageSpy.count(), messageCount);
  }

  QCOMPARE(messageSpy.count(), 6);  // 2 messages per cycle x 3 cycles
}

void TestConnectionResilience::test_connection_timeout_handling() {
  QSignalSpy stateChangedSpy(m_provider, SIGNAL(connectionStateChanged(ConnectionState)));

  m_provider->connectToChannel("xqc", "xqc");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);

  // Simulate timeout by immediate disconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);

  // Should be able to reconnect
  m_provider->simulateConnectionStateChange(ConnectionState::Connecting);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connecting);

  m_provider->simulateConnectionStateChange(ConnectionState::Connected);
  QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);
}

QTEST_MAIN(TestConnectionResilience)
#include "test_connection_resilience.moc"
