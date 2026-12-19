#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/chat_input.h"
#include "ui/chat/chat_paint_view.h"

class TestMessageSendingWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void typingEnterSendsOverWebsocketAndDisplaysLocalEcho() {
        const int account = app->addAccount("writer");
        QVERIFY(account > 0);
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        auto* input = app->tabs()->findChild<EmoteTextEdit*>("chatMessageInput");
        auto* view = app->tabs()->findChild<ChatPaintView*>();
        QVERIFY(input && view);
        QTRY_VERIFY(input->isEnabled());
        const int before = view->messageCount();
        input->setFocus();
        QTest::keyClicks(input, "Hello from the actual input");
        QTest::keyClick(input, Qt::Key_Return);
        QTRY_VERIFY(app->frames.contains("PRIVMSG #alpha :Hello from the actual input"));
        QTRY_COMPARE(view->messageCount(), before + 1);
        QCOMPARE(input->toMessageText(), QString());
        app->publish("alpha", "Server response");
        QTRY_COMPARE(view->messageCount(), before + 2);
    }
    void replyButtonStateProducesAnIrcReplyTag() {
        const int account = app->addAccount("writer");
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        auto* chatInput = app->tabs()->findChild<ChatInput*>();
        auto* edit = chatInput->findChild<EmoteTextEdit*>();
        QVERIFY(edit);
        chatInput->setReplyTo("original-123", "Fixture");
        QTest::keyClicks(edit, "A real reply");
        QTest::mouseClick(DesktopTestHarness::button(chatInput, "Chat"), Qt::LeftButton);
        QTRY_VERIFY(app->frames.contains("@reply-parent-msg-id=original-123 PRIVMSG #alpha :A real reply"));
        QCOMPARE(edit->toMessageText(), QString());
    }
    void anonymousViewCannotSend() {
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        auto* input = app->tabs()->findChild<EmoteTextEdit*>();
        QVERIFY(input);
        QVERIFY(!input->isEnabled());
        auto* send = DesktopTestHarness::button(app->tabs(), "Chat");
        QVERIFY(send && !send->isEnabled());
        QVERIFY(app->frames.filter("PRIVMSG").isEmpty());
    }
};
QTEST_MAIN(TestMessageSendingWorkflow)
#include "test_message_sending_workflow.moc"
