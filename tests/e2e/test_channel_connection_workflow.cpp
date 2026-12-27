#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/split/split_pane.h"
#include "services/channel_store.h"

class TestChannelConnectionWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void websocketMessagesReachTheActualChatView() {
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        auto* view = app->tabs()->findChild<ChatPaintView*>();
        QVERIFY(view);
        const int before = view->messageCount();
        app->publish("alpha", "Message from the local IRC server", "incoming-1");
        QTRY_COMPARE(view->messageCount(), before + 1);
        const auto messages = ChatConnectionManager::instance()->messages({PlatformType::Twitch, "alpha", 0});
        QCOMPARE(messages.last().rawContent(), QString("Message from the local IRC server"));
        QCOMPARE(messages.last().id(), QString("incoming-1"));
    }
    void reconnectUsesTheRealProviderAndResumesDelivery() {
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        auto* connection = ChatConnectionManager::instance()->getConnection({PlatformType::Twitch, "alpha", 0});
        QVERIFY(connection);
        QSignalSpy states(connection->provider, &ChatProvider::connectionStateChanged);
        app->disconnectChat("alpha");
        QTRY_VERIFY(states.count() >= 1);
        QTRY_VERIFY_WITH_TIMEOUT(app->connected("alpha"), 6000);
        auto* view = app->tabs()->findChild<ChatPaintView*>();
        QVERIFY(view);
        const int before = view->messageCount();
        app->publish("alpha", "After reconnect");
        QTRY_COMPARE(view->messageCount(), before + 1);
    }
    void closingTheLastTabClosesItsChat() {
        const int tab = app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        ChatTabManager::instance()->closeTab(tab);
        QTRY_VERIFY(!app->tabs()->findChild<ChatPaintView*>());
        QVERIFY(ChatConnectionManager::instance()->allConnectionKeys().isEmpty());
    }
    void pollingUpdatesStandaloneAndSplitTabDots() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(first, ViewKey::chat({PlatformType::Twitch, "bravo", 0}), "bravo",
                             manager->tab(first)->splitTree.rootId(), SplitDirection::Horizontal, false);
        auto* firstDot = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), first)->findChild<QWidget*>("channelLiveIndicator");
        auto* secondDot = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), second)->findChild<QWidget*>("channelLiveIndicator");
        QVERIFY(firstDot && secondDot);
        app->setLive("bravo", true);
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        QVERIFY(QMetaObject::invokeMethod(sidebar, "updateStreamStatuses"));
        const ChannelKey liveKey{PlatformType::Twitch, "bravo"};
        QTRY_VERIFY2(ChannelStore::instance()->channel(liveKey)->isLive,
                     qPrintable(app->httpRequests.filter("/streams").join('\n')));
        QTRY_VERIFY(!firstDot->isHidden());
        QTRY_VERIFY(!secondDot->isHidden());
        app->setLive("bravo", false);
        QVERIFY(QMetaObject::invokeMethod(sidebar, "updateStreamStatuses"));
        QTRY_VERIFY(firstDot->isHidden());
        QTRY_VERIFY(secondDot->isHidden());
        QVERIFY(!app->httpRequests.filter("/twitch/streams").isEmpty());
    }
    void aNewChannelShowsItsLiveStatusWithoutWaitingForThePoll() {
        app->setLive("bravo", true);
        app->open("bravo");
        QTRY_VERIFY(ChannelStore::instance()->channel({PlatformType::Twitch, "bravo"})->isLive);
    }
    void aCombinedTabShowsTheLiveStatusOfEachChannel() {
        const int id = app->open("bravo");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, "alpha", 0}), "alpha",
                              manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, true);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        app->setLive("bravo", true);
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        QVERIFY(QMetaObject::invokeMethod(sidebar, "updateStreamStatuses"));

        QHash<QString, QWidget*> dots;
        for (auto* pane : app->tabs()->splitContainer()->findChildren<SplitPane*>())
            dots[pane->title()] = pane->findChild<QWidget*>("paneLiveDot");
        QVERIFY(dots.value("alpha") && dots.value("bravo"));
        QTRY_VERIFY(dots["bravo"]->isVisible());
        QVERIFY(!dots["alpha"]->isVisible());
        app->setLive("bravo", false);
    }
};
QTEST_MAIN(TestChannelConnectionWorkflow)
#include "test_channel_connection_workflow.moc"
