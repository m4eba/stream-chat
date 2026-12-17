#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"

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
    void onlyMessagesWithEmotesReserveRoomForThem() {
        ChatMessage plain("1", "alpha", ChatUser(), "hello", PlatformType::Twitch);
        plain.setFragments({MessageFragment::createText("hello")});
        ChatMessage withEmote("2", "alpha", ChatUser(), "Kappa", PlatformType::Twitch);
        withEmote.setFragments({MessageFragment::createEmote(Emote("25", "Kappa", EmoteProvider::Twitch,
                                                                     QUrl(), QUrl(), QUrl(), false, false), "Kappa")});
        MessageLayout small(plain), tall(withEmote);
        small.layout(600, 48, 10, true, true);
        tall.layout(600, 48, 10, true, true);
        QVERIFY(small.height() < 48);
        QVERIFY(tall.height() >= 48);
        QCOMPARE(MessageLayout::estimateHeight(plain, 48, 10), small.height());
        QCOMPARE(MessageLayout::estimateHeight(withEmote, 48, 10), tall.height());
    }
};
QTEST_MAIN(TestChatFeatures)
#include "test_chat_features.moc"
