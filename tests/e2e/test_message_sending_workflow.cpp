#include <QtTest/QtTest>
#include <QApplication>
#include "fixtures/message_fixtures.h"
#include "helpers/mock_chat_provider.h"
#include "helpers/database_test_helper.h"

/**
 * End-to-end tests for message sending and receiving workflow.
 * Tests complete message flow from user input to delivery and display.
 */
class TestMessageSendingWorkflow : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_simple_text_message_sending();
  void test_multiline_message_sending();
  void test_message_with_emotes();
  void test_message_reply_workflow();
  void test_message_deletion_workflow();
  void test_message_ordering_verification();

 private:
  QApplication* m_app = nullptr;
  MockChatProvider* m_provider = nullptr;
  DatabaseTestHelper* m_dbHelper = nullptr;
};

void TestMessageSendingWorkflow::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_provider = new MockChatProvider(this);
  m_provider->setPlatformType(PlatformType::Twitch);

  m_dbHelper = new DatabaseTestHelper(this);
  m_dbHelper->initialize();
}

void TestMessageSendingWorkflow::cleanupTestCase() {
  m_dbHelper->cleanup();
  delete m_provider;
  delete m_dbHelper;
}

void TestMessageSendingWorkflow::test_simple_text_message_sending() {
  // Simulate workflow:
  // 1. User types message in chat input
  // 2. User presses Enter/clicks Send
  // 3. Message is sent to server
  // 4. Server echoes message back
  // 5. Message appears in chat view with own user badge

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy sentSpy(m_provider, SIGNAL(messageSent(QString)));

  // User types and sends message
  QString messageText = "Hello world! This is a test message.";
  m_provider->sendMessage(messageText);

  // Verify message was sent
  QVERIFY(!m_provider->sentMessages().isEmpty());
  QCOMPARE(m_provider->sentMessages().last(), messageText);

  // Verify sent message is recorded
  QStringList sent = m_provider->sentMessages();
  QCOMPARE(sent.count(), 1);
  QCOMPARE(sent.first(), messageText);
}

void TestMessageSendingWorkflow::test_multiline_message_sending() {
  // Simulate workflow:
  // 1. User types multiline message (Shift+Enter for line breaks)
  // 2. User sends message
  // 3. Multiline message is preserved in chat

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  // User types multiline message
  QString multilineMessage = "Line 1\nLine 2\nLine 3";
  m_provider->sendMessage(multilineMessage);

  // Verify multiline message sent correctly
  QStringList sent = m_provider->sentMessages();
  QCOMPARE(sent.count(), 1);
  QCOMPARE(sent.first(), multilineMessage);

  // Verify line breaks preserved
  QVERIFY(sent.first().contains("\n"));
  QCOMPARE(sent.first().split("\n").count(), 3);
}

void TestMessageSendingWorkflow::test_message_with_emotes() {
  // Simulate workflow:
  // 1. User types message with known emote codes
  // 2. User sends message
  // 3. Emotes are parsed and highlighted in message
  // 4. Message is stored with emote positions

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy receiveSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // User sends message with emotes (text form)
  QString messageWithEmotes = "Kappa this is great Kappa";
  m_provider->sendMessage(messageWithEmotes);

  // Verify sent
  QCOMPARE(m_provider->sentMessages().count(), 1);

  // Simulate receiving message back with emotes parsed
  ChatMessage msgWithEmotes = Fixtures::messageWithEmotes(
      {Emote("Kappa", 0, "25"),  // Twitch emote ID for Kappa
       Emote("Kappa", 1, "25")});

  m_provider->simulateMessage(msgWithEmotes);

  // Verify message received with emote fragments
  QCOMPARE(receiveSpy.count(), 1);
  ChatMessage received = receiveSpy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());
  // Verify fragments contain emotes
  QVERIFY(!received.fragments().isEmpty());
}

void TestMessageSendingWorkflow::test_message_reply_workflow() {
  // Simulate workflow:
  // 1. User receives message from someone
  // 2. User clicks reply button on message
  // 3. Reply input is activated with context (quoted text)
  // 4. User types reply message
  // 5. Message is sent as reply

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy receiveSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // Receive initial message
  ChatMessage originalMsg = Fixtures::simpleChatMessage("This is the original message");
  m_provider->simulateMessage(originalMsg);

  QCOMPARE(receiveSpy.count(), 1);

  // User replies to message
  QString replyId = "12345";  // Message ID being replied to
  ChatMessage replyMsg = Fixtures::replyMessage(replyId);

  m_provider->sendMessage(replyMsg.rawContent());

  // Verify reply was sent
  QStringList sent = m_provider->sentMessages();
  QCOMPARE(sent.count(), 1);

  // Simulate receiving reply back
  m_provider->simulateMessage(replyMsg);

  QCOMPARE(receiveSpy.count(), 2);
  ChatMessage receivedReply = receiveSpy.at(1).at(0).value<ChatMessage>();
  QVERIFY(receivedReply.isValid());
}

void TestMessageSendingWorkflow::test_message_deletion_workflow() {
  // Simulate workflow:
  // 1. User sends message
  // 2. User clicks "Delete" on their own message
  // 3. Message is marked as deleted (or removed)
  // 4. Deleted message appears crossed out or hidden

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy receiveSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // User sends initial message
  QString originalContent = "This message will be deleted";
  m_provider->sendMessage(originalContent);

  // Verify message sent
  QCOMPARE(m_provider->sentMessages().count(), 1);

  // Simulate receiving the sent message
  ChatMessage sentMsg = Fixtures::simpleChatMessage(originalContent);
  m_provider->simulateMessage(sentMsg);

  QCOMPARE(receiveSpy.count(), 1);

  // User deletes the message (simulated by receiving deleted message)
  ChatMessage deletedMsg = Fixtures::deletedMessage();
  m_provider->simulateMessage(deletedMsg);

  QCOMPARE(receiveSpy.count(), 2);
  ChatMessage received = receiveSpy.at(1).at(0).value<ChatMessage>();

  // Verify message is marked as deleted
  QVERIFY(received.isDeleted());
}

void TestMessageSendingWorkflow::test_message_ordering_verification() {
  // Simulate workflow:
  // 1. User sends multiple messages
  // 2. Messages are received back in order
  // 3. Chat view displays messages in correct chronological order
  // 4. No message ordering issues or duplicates

  m_provider->connectToChannel("testchannel", "testchannel");
  m_provider->simulateConnectionStateChange(ConnectionState::Connected);

  QSignalSpy receiveSpy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  // Send 10 sequential messages
  const int messageCount = 10;
  QStringList messageTexts;

  for (int i = 0; i < messageCount; ++i) {
    QString msgText = QString("Message number %1 of %2")
                          .arg(i + 1)
                          .arg(messageCount);
    messageTexts.append(msgText);
    m_provider->sendMessage(msgText);
  }

  // Verify all sent
  QCOMPARE(m_provider->sentMessages().count(), messageCount);

  // Simulate receiving all messages in order
  for (int i = 0; i < messageCount; ++i) {
    ChatMessage msg = Fixtures::simpleChatMessage(messageTexts.at(i));
    m_provider->simulateMessage(msg);
  }

  // Verify all messages received
  QCOMPARE(receiveSpy.count(), messageCount);

  // Verify ordering
  for (int i = 0; i < messageCount; ++i) {
    ChatMessage received = receiveSpy.at(i).at(0).value<ChatMessage>();
    QVERIFY(received.rawContent().contains(QString::number(i + 1)));
    QVERIFY(received.rawContent().contains(messageTexts.at(i)));
  }

  // Verify no duplicates (count should be exactly messageCount, not more)
  QCOMPARE(receiveSpy.count(), messageCount);

  // Verify sequence integrity
  for (int i = 1; i < messageCount; ++i) {
    ChatMessage prev = receiveSpy.at(i - 1).at(0).value<ChatMessage>();
    ChatMessage curr = receiveSpy.at(i).at(0).value<ChatMessage>();

    // Verify they're different messages
    QVERIFY(prev.rawContent() != curr.rawContent());

    // Verify correct ordering
    int prevNum = i;  // Message number (1-based) = index + 1
    int currNum = i + 1;
    QVERIFY(prev.rawContent().contains(QString::number(prevNum)));
    QVERIFY(curr.rawContent().contains(QString::number(currNum)));
  }
}

QTEST_MAIN(TestMessageSendingWorkflow)
#include "test_message_sending_workflow.moc"
