#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/chat_input.h"

class TestChatInputWidget : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void enterSubmitsAndClearsTheActualInput() {
        ChatInput input;
        input.show();
        input.setEnabled(true);
        input.setAnonymous(false);
        QSignalSpy submitted(&input, &ChatInput::messageSubmitted);
        auto* edit = input.findChild<EmoteTextEdit*>();
        QVERIFY(edit);
        QTest::keyClicks(edit, "Actual input");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(submitted.count(), 1);
        QCOMPARE(submitted.first().first().toString(), QString("Actual input"));
        QCOMPARE(input.text(), QString());
    }
    void emptyAndWhitespaceOnlyTextDoNotSubmit() {
        ChatInput input;
        input.show();
        input.setEnabled(true);
        input.setAnonymous(false);
        auto* edit = input.findChild<EmoteTextEdit*>();
        QVERIFY(edit);
        QSignalSpy submitted(&input, &ChatInput::messageSubmitted);
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(submitted.count(), 0);
        QTest::keyClicks(edit, "   ");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(submitted.count(), 0);
    }
    void replySubmissionIncludesTheOriginalMessageId() {
        ChatInput input;
        input.show();
        input.setEnabled(true);
        input.setAnonymous(false);
        input.setReplyTo("message-42", "Fixture");
        QSignalSpy replied(&input, &ChatInput::replySubmitted);
        auto* edit = input.findChild<EmoteTextEdit*>();
        QTest::keyClicks(edit, "Reply text");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(replied.count(), 1);
        QCOMPARE(replied.first().at(0).toString(), QString("Reply text"));
        QCOMPARE(replied.first().at(1).toString(), QString("message-42"));
    }
};
QTEST_MAIN(TestChatInputWidget)
#include "test_chat_input_widget.moc"
