#include <QtTest/QtTest>
#include <QDateTime>
#include "core/models/chat_message.h"
#include "fixtures/message_fixtures.h"
#include "fixtures/emote_fixtures.h"

class TestChatMessage : public QObject {
    Q_OBJECT

private slots:
    void testConstruction();
    void testSimpleMessage();
    void testDeletedMessage();
    void testReplyMessage();
    void testMessageType();
    void testMessageFragments();
    void testMessageValidity();
    void testHighlightedMessage();

};

void TestChatMessage::testConstruction() {
    ChatMessage msg = Fixtures::simpleChatMessage("Hello world");

    QVERIFY(!msg.user().id().isEmpty());
    QCOMPARE(msg.rawContent(), QString("Hello world"));
    QVERIFY(!msg.isDeleted());
    QVERIFY(msg.isValid());
}

void TestChatMessage::testSimpleMessage() {
    ChatMessage msg = Fixtures::simpleChatMessage("Test message", "123", "testuser");

    QCOMPARE(msg.user().id(), QString("123"));
    QCOMPARE(msg.user().username(), QString("testuser"));
    QCOMPARE(msg.rawContent(), QString("Test message"));
    QVERIFY(msg.timestamp().isValid());
}

void TestChatMessage::testDeletedMessage() {
    ChatMessage msg = Fixtures::deletedMessage();

    QVERIFY(msg.isDeleted());
    QCOMPARE(msg.rawContent(), QString("This message was deleted"));
}

void TestChatMessage::testReplyMessage() {
    const QString parentId = "parent-msg-123";
    ChatMessage msg = Fixtures::replyMessage(parentId, "This is a reply");

    QCOMPARE(msg.replyToId(), parentId);
    QCOMPARE(msg.rawContent(), QString("This is a reply"));
    QVERIFY(msg.isReply());
}

void TestChatMessage::testMessageType() {
    ChatMessage msg = Fixtures::simpleChatMessage("action message");
    msg.setMessageType(MessageType::Action);

    QCOMPARE(msg.messageType(), MessageType::Action);

    ChatMessage sysMsg = Fixtures::simpleChatMessage("system message");
    sysMsg.setMessageType(MessageType::System);
    QCOMPARE(sysMsg.messageType(), MessageType::System);
}

void TestChatMessage::testMessageFragments() {
    ChatMessage msg = Fixtures::simpleChatMessage("Hello world");

    // Get initial fragment count
    size_t initialCount = msg.fragments().size();

    // Add text fragment
    msg.addFragment(MessageFragment::createText("Hello "));
    QCOMPARE(static_cast<int>(msg.fragments().size()), static_cast<int>(initialCount + 1));
    QCOMPARE(msg.fragments()[initialCount].type, FragmentType::Text);

    // Add emote fragment
    Emote emote = Fixtures::twitchEmote();
    msg.addFragment(MessageFragment::createEmote(emote, "Kappa"));
    QCOMPARE(static_cast<int>(msg.fragments().size()), static_cast<int>(initialCount + 2));
    QCOMPARE(msg.fragments()[initialCount + 1].type, FragmentType::Emote);
}

void TestChatMessage::testMessageValidity() {
    ChatMessage validMsg = Fixtures::simpleChatMessage("Valid");
    QVERIFY(validMsg.isValid());

    // Empty message should still be valid if it has an ID from fixture
    QVERIFY(!validMsg.id().isEmpty());
}

void TestChatMessage::testHighlightedMessage() {
    ChatMessage msg = Fixtures::simpleChatMessage("Highlighted message");
    QVERIFY(!msg.isHighlighted());

    msg.setHighlighted(true);
    QVERIFY(msg.isHighlighted());
}

QTEST_MAIN(TestChatMessage)
#include "test_chat_message.moc"
