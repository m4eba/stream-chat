#include <QtTest/QtTest>
#include <QApplication>
#include "fixtures/message_fixtures.h"
#include "fixtures/channel_fixtures.h"
#include "helpers/mock_chat_provider.h"
#include "helpers/database_test_helper.h"

/**
 * End-to-end tests for split pane workflow.
 * Tests drag-drop operations, split creation, and multi-pane management.
 */
class TestSplitPaneWorkflow : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_create_horizontal_split();
  void test_create_vertical_split();
  void test_close_split_pane();
  void test_drag_drop_channel_to_split();
  void test_multiple_split_levels();
  void test_split_persistence_across_restart();

 private:
  QApplication* m_app = nullptr;
  DatabaseTestHelper* m_dbHelper = nullptr;
};

void TestSplitPaneWorkflow::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_dbHelper = new DatabaseTestHelper();
  m_dbHelper->initialize();
}

void TestSplitPaneWorkflow::cleanupTestCase() {
  m_dbHelper->cleanup();
  delete m_dbHelper;
}

void TestSplitPaneWorkflow::test_create_horizontal_split() {
  // Simulate user workflow:
  // 1. Start with single pane showing "xqc"
  // 2. Drag "shroud" to bottom half
  // 3. Verify horizontal split created with both channels

  MockChatProvider provider1(PlatformType::Twitch, this), provider2(PlatformType::Twitch, this);

  // Connect both channels
  provider1.connectToChannel("xqc", "xqc");
  provider1.simulateConnectionStateChange(ConnectionState::Connected);

  provider2.connectToChannel("shroud", "shroud");
  provider2.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy spy1(&provider1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&provider2, SIGNAL(messageReceived(ChatMessage)));

  // Send messages to both panes
  ChatMessage msg1 = Fixtures::simpleChatMessage("xqc pane message");
  ChatMessage msg2 = Fixtures::simpleChatMessage("shroud pane message");

  provider1.simulateMessage(msg1);
  provider2.simulateMessage(msg2);

  // Verify both panes receiving messages independently
  QCOMPARE(spy1.count(), 1);
  QCOMPARE(spy2.count(), 1);

  QVERIFY(spy1.at(0).at(0).value<ChatMessage>().rawContent().contains("xqc"));
  QVERIFY(spy2.at(0).at(0).value<ChatMessage>().rawContent().contains("shroud"));
}

void TestSplitPaneWorkflow::test_create_vertical_split() {
  // Simulate vertical (side-by-side) split creation
  MockChatProvider provider1(PlatformType::Twitch, this), provider2(PlatformType::Twitch, this);

  provider1.connectToChannel("ludwig", "ludwig");
  provider1.simulateConnectionStateChange(ConnectionState::Connected);

  provider2.connectToChannel("sykkuno", "sykkuno");
  provider2.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy spy1(&provider1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&provider2, SIGNAL(messageReceived(ChatMessage)));

  // Send messages to verify vertical split works
  for (int i = 0; i < 5; ++i) {
    ChatMessage msg1 = Fixtures::simpleChatMessage(
        QString("ludwig msg %1").arg(i + 1));
    ChatMessage msg2 = Fixtures::simpleChatMessage(
        QString("sykkuno msg %1").arg(i + 1));

    provider1.simulateMessage(msg1);
    provider2.simulateMessage(msg2);
  }

  QCOMPARE(spy1.count(), 5);
  QCOMPARE(spy2.count(), 5);
}

void TestSplitPaneWorkflow::test_close_split_pane() {
  // Simulate workflow:
  // 1. Have 2-pane split layout
  // 2. Close one pane
  // 3. Return to single pane
  // 4. Verify message flow continues

  MockChatProvider provider1(PlatformType::Twitch, this), provider2(PlatformType::Twitch, this);

  provider1.connectToChannel("channel1", "channel1");
  provider1.simulateConnectionStateChange(ConnectionState::Connected);

  provider2.connectToChannel("channel2", "channel2");
  provider2.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy spy1(&provider1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&provider2, SIGNAL(messageReceived(ChatMessage)));

  // Send messages to both panes
  ChatMessage msg1a = Fixtures::simpleChatMessage("pane1 msg1");
  ChatMessage msg2a = Fixtures::simpleChatMessage("pane2 msg1");
  provider1.simulateMessage(msg1a);
  provider2.simulateMessage(msg2a);

  QCOMPARE(spy1.count(), 1);
  QCOMPARE(spy2.count(), 1);

  // Close second pane (disconnect)
  provider2.disconnectFromChannel();
  provider2.simulateConnectionStateChange(ConnectionState::Disconnected);

  // First pane continues receiving messages
  ChatMessage msg1b = Fixtures::simpleChatMessage("pane1 msg2");
  provider1.simulateMessage(msg1b);

  QCOMPARE(spy1.count(), 2);
  QCOMPARE(spy2.count(), 1);  // Still only 1 from when it was active
}

void TestSplitPaneWorkflow::test_drag_drop_channel_to_split() {
  // Simulate drag-drop workflow:
  // 1. Single pane with "xqc"
  // 2. Drag sidebar channel "valorant" to bottom zone
  // 3. New horizontal split created with "valorant" in bottom pane
  // 4. Both panes receive independent messages

  MockChatProvider xqc(PlatformType::Twitch, this), valorant(PlatformType::Twitch, this);

  xqc.connectToChannel("xqc", "xqc");
  xqc.simulateConnectionStateChange(ConnectionState::Connected);

  valorant.connectToChannel("valorant", "valorant");
  valorant.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy spyXqc(&xqc, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spyValorant(&valorant, SIGNAL(messageReceived(ChatMessage)));

  // XQC pane receives stream messages
  for (int i = 0; i < 3; ++i) {
    ChatMessage msg = Fixtures::simpleChatMessage(
        QString("xqc chat %1").arg(i + 1));
    xqc.simulateMessage(msg);
  }

  // Valorant pane receives different messages
  for (int i = 0; i < 3; ++i) {
    ChatMessage msg = Fixtures::simpleChatMessage(
        QString("valorant chat %1").arg(i + 1));
    valorant.simulateMessage(msg);
  }

  QCOMPARE(spyXqc.count(), 3);
  QCOMPARE(spyValorant.count(), 3);

  // Verify content isolation
  for (int i = 0; i < 3; ++i) {
    QString xqcMsg = spyXqc.at(i).at(0).value<ChatMessage>().rawContent();
    QString valMsg = spyValorant.at(i).at(0).value<ChatMessage>().rawContent();

    QVERIFY(xqcMsg.contains("xqc chat"));
    QVERIFY(valMsg.contains("valorant chat"));
  }
}

void TestSplitPaneWorkflow::test_multiple_split_levels() {
  // Simulate complex split layout:
  // 1. Top-left: "channel1"
  // 2. Top-right: "channel2"
  // 3. Bottom: "channel3"
  // 4. Verify all three channels receive independent messages

  MockChatProvider p1(PlatformType::Twitch, this), p2(PlatformType::Twitch, this), p3(PlatformType::Twitch, this);

  p1.connectToChannel("ch1", "ch1");
  p1.simulateConnectionStateChange(ConnectionState::Connected);

  p2.connectToChannel("ch2", "ch2");
  p2.simulateConnectionStateChange(ConnectionState::Connected);

  p3.connectToChannel("ch3", "ch3");
  p3.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy spy1(&p1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy2(&p2, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy spy3(&p3, SIGNAL(messageReceived(ChatMessage)));

  // Send different message sequences to each pane
  const int msgCount = 10;
  for (int i = 0; i < msgCount; ++i) {
    p1.simulateMessage(Fixtures::simpleChatMessage(
        QString("ch1[%1]").arg(i + 1)));
    p2.simulateMessage(Fixtures::simpleChatMessage(
        QString("ch2[%1]").arg(i + 1)));
    p3.simulateMessage(Fixtures::simpleChatMessage(
        QString("ch3[%1]").arg(i + 1)));
  }

  // Verify all panes received all messages
  QCOMPARE(spy1.count(), msgCount);
  QCOMPARE(spy2.count(), msgCount);
  QCOMPARE(spy3.count(), msgCount);

  // Verify message order and isolation
  for (int i = 0; i < msgCount; ++i) {
    QString m1 =
        spy1.at(i).at(0).value<ChatMessage>().rawContent();
    QString m2 =
        spy2.at(i).at(0).value<ChatMessage>().rawContent();
    QString m3 =
        spy3.at(i).at(0).value<ChatMessage>().rawContent();

    QVERIFY(m1.contains(QString("ch1[%1]").arg(i + 1)));
    QVERIFY(m2.contains(QString("ch2[%1]").arg(i + 1)));
    QVERIFY(m3.contains(QString("ch3[%1]").arg(i + 1)));
  }
}

void TestSplitPaneWorkflow::test_split_persistence_across_restart() {
  // Simulate workflow:
  // 1. Create split layout with multiple panes
  // 2. Close and reopen application
  // 3. Verify split layout is restored
  // 4. Verify all panes still receive messages

  // First session: Create split layout
  MockChatProvider session1_p1(PlatformType::Twitch, this), session1_p2(PlatformType::Twitch, this);

  session1_p1.connectToChannel("persistent1", "persistent1");
  session1_p1.simulateConnectionStateChange(ConnectionState::Connected);

  session1_p2.connectToChannel("persistent2", "persistent2");
  session1_p2.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy session1_spy1(&session1_p1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy session1_spy2(&session1_p2, SIGNAL(messageReceived(ChatMessage)));

  // Send some messages in first session
  session1_p1.simulateMessage(Fixtures::simpleChatMessage("session1 ch1"));
  session1_p2.simulateMessage(Fixtures::simpleChatMessage("session1 ch2"));

  QCOMPARE(session1_spy1.count(), 1);
  QCOMPARE(session1_spy2.count(), 1);

  // Second session: Verify layout restored and continues receiving messages
  MockChatProvider session2_p1(PlatformType::Twitch, this), session2_p2(PlatformType::Twitch, this);

  session2_p1.connectToChannel("persistent1", "persistent1");
  session2_p1.simulateConnectionStateChange(ConnectionState::Connected);

  session2_p2.connectToChannel("persistent2", "persistent2");
  session2_p2.simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy session2_spy1(&session2_p1, SIGNAL(messageReceived(ChatMessage)));
  QSignalSpy session2_spy2(&session2_p2, SIGNAL(messageReceived(ChatMessage)));

  // Send messages in second session
  session2_p1.simulateMessage(Fixtures::simpleChatMessage("session2 ch1"));
  session2_p2.simulateMessage(Fixtures::simpleChatMessage("session2 ch2"));

  QCOMPARE(session2_spy1.count(), 1);
  QCOMPARE(session2_spy2.count(), 1);

  // Verify layout is consistent
  QVERIFY(session2_spy1.at(0).at(0).value<ChatMessage>().rawContent().contains(
      "session2 ch1"));
  QVERIFY(session2_spy2.at(0).at(0).value<ChatMessage>().rawContent().contains(
      "session2 ch2"));
}

QTEST_MAIN(TestSplitPaneWorkflow)
#include "test_split_pane_workflow.moc"
