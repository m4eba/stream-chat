#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/chat/chat_paint_view.h"

class TestChatFeatures : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void historyLimitAppliesToTheActualPaintedView() {
        ChatPaintView view;
        view.resize(600, 400);
        view.show();
        view.setMessageLimit(3);
        for (int i = 0; i < 10; ++i) {
            ChatMessage message(QString::number(i), "alpha", ChatUser(),
                                QString("Message %1").arg(i), PlatformType::Twitch);
            view.addMessage(message);
        }
        QTRY_COMPARE(view.messageCount(), 3);
        view.clearMessages();
        QCOMPARE(view.messageCount(), 0);
    }
    void clearingBeforeTheBatchTimerCannotRestoreOldMessages() {
        ChatPaintView view;
        view.resize(600, 400);
        view.show();
        ChatMessage message("queued", "alpha", ChatUser(), "Queued before clear", PlatformType::Twitch);
        view.addMessage(message);
        view.clearMessages();
        QTest::qWait(100);
        QCOMPARE(view.messageCount(), 0);
    }
};
QTEST_MAIN(TestChatFeatures)
#include "test_chat_features.moc"
