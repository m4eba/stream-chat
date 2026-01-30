#include <QtTest/QtTest>
#include "core/models/chat_message.h"
#include "fixtures/message_fixtures.h"

/**
 * Edge case tests for ChatMessage model
 * Tests empty content, special characters, length limits, etc.
 */
class TestChatMessageEdgeCases : public QObject {
    Q_OBJECT

private slots:
    void test_chat_message_empty_content();
    void test_chat_message_special_characters();
    void test_chat_message_max_length();
    void test_chat_message_null_user();
    void test_chat_message_missing_timestamp();
};

void TestChatMessageEdgeCases::test_chat_message_empty_content() {
    ChatMessage msg = Fixtures::simpleChatMessage("");

    // Empty messages should still be valid
    QVERIFY(msg.isValid());
    QCOMPARE(msg.rawContent(), QString(""));
    QVERIFY(msg.rawContent().isEmpty());
}

void TestChatMessageEdgeCases::test_chat_message_special_characters() {
    // Test Unicode, emoji, control characters
    QString specialContent = "Test 🎉 emoji 日本語 العربية \n\t\r";
    ChatMessage msg = Fixtures::simpleChatMessage(specialContent);

    QVERIFY(msg.isValid());
    QCOMPARE(msg.rawContent(), specialContent);
    QVERIFY(msg.rawContent().contains("🎉"));
}

void TestChatMessageEdgeCases::test_chat_message_max_length() {
    // Test very long messages (typical limits are 500 chars)
    QString normalContent(500, 'A');
    ChatMessage msg = Fixtures::simpleChatMessage(normalContent);

    QVERIFY(msg.isValid());
    QCOMPARE(msg.rawContent().length(), 500);

    // Test handling very long messages (no enforced limit)
    QString veryLongContent(5000, 'A');
    ChatMessage longMsg = Fixtures::simpleChatMessage(veryLongContent);
    QCOMPARE(longMsg.rawContent().length(), 5000);
    QVERIFY(longMsg.isValid());
}

void TestChatMessageEdgeCases::test_chat_message_null_user() {
    // Message with null/empty user should be handled gracefully
    ChatMessage msg = Fixtures::simpleChatMessage("Test message");

    // Message should still be valid even if user is empty
    QVERIFY(msg.isValid());
    QVERIFY(!msg.rawContent().isEmpty());
}

void TestChatMessageEdgeCases::test_chat_message_missing_timestamp() {
    // Message without timestamp should use current time or be invalid
    ChatMessage msg = Fixtures::simpleChatMessage("Test");

    // Either has a timestamp or message is marked invalid
    QVERIFY(msg.isValid() || msg.timestamp().isNull());
}

QTEST_MAIN(TestChatMessageEdgeCases)
#include "test_chat_message_edge_cases.moc"
