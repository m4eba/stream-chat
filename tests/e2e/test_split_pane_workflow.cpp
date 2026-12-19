#include <QtTest>
#include <QJsonArray>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "services/window_manager.h"
#include "ui/split/split_pane.h"
#include "ui/chat_window.h"

class TestSplitPaneWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void droppingATabCreatesTheRequestedSplit_data() {
        QTest::addColumn<int>("zone");
        QTest::newRow("left") << 0;
        QTest::newRow("right") << 1;
        QTest::newRow("top") << 2;
        QTest::newRow("bottom") << 3;
    }
    void droppingATabCreatesTheRequestedSplit() {
        QFETCH(int, zone);
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        ChatTabManager::instance()->setActiveTab(first);
        QTest::qWait(50);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* target = app->tabs()->splitContainer()->findChild<SplitPane*>();
        auto* source = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), second);
        QVERIFY(source && target);
        QPoint point(target->width() / 2, target->height() / 2);
        if (zone == 0) point.setX(5);
        if (zone == 1) point.setX(target->width() - 6);
        if (zone == 2) point.setY(35);
        if (zone == 3) point.setY(target->height() - 6);
        QVERIFY(DesktopTestHarness::drag(source, {15, 10}, target, point));
        auto* manager = ChatTabManager::instance();
        QTRY_COMPARE(manager->tab(first)->splitTree.allLeaves().size(), 2);
        const auto& tree = manager->tab(first)->splitTree;
        const auto* root = tree.node(tree.rootId());
        QVERIFY(root && !root->isLeaf());
        QCOMPARE(root->direction, zone < 2 ? SplitDirection::Horizontal : SplitDirection::Vertical);
        const auto* inserted = tree.node((zone == 0 || zone == 2) ? root->childA : root->childB);
        QVERIFY(inserted);
        QCOMPARE(inserted->view.channel.channelId, QString("bravo"));
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 2);
        QCOMPARE(app->tabs()->tabCount(), 1);
    }
    void everyPaneShowsItsOwnLiveStatus() {
        const int id = app->open("alpha");
        ChatTabManager::instance()->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, "bravo", 0}), "bravo",
            ChatTabManager::instance()->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        ChannelStore::instance()->addChannel({PlatformType::Twitch, "bravo"}, "bravo", "bravo");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto live = [this](const QString& channel) {
            for (auto* pane : app->tabs()->splitContainer()->findChildren<SplitPane*>())
                if (pane->title() == channel)
                    return pane->findChild<QWidget*>("paneLiveDot")->isVisible();
            return false;
        };
        QVERIFY(!live("alpha") && !live("bravo"));
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "bravo"}, true, 710);
        QVERIFY(!live("alpha"));
        QVERIFY(live("bravo"));
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "bravo"}, false, 0);
        QVERIFY(!live("bravo"));
    }
    void escapeOutsideTheWindowKeepsTheOriginalTab() {
        const int id = app->open("alpha");
        auto* source = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id);
        QVERIFY(DesktopTestHarness::drag(source, {15, 10}, app->window(), {1200, 900}, true));
        QVERIFY(ChatTabManager::instance()->tab(id));
        QCOMPARE(app->tabs()->tabCount(), 1);
        QCOMPARE(WindowManager::instance()->windows().size(), 0);
    }
    void splitLayoutAndNameSurviveARealProcessRestart() {
        QTemporaryDir root;
        const auto written = DesktopTestHarness::persistedSession(root.path(), "seed");
        QVERIFY(!written.isEmpty());
        const auto restored = DesktopTestHarness::persistedSession(root.path(), "inspect");
        QVERIFY(!restored.isEmpty());
        QCOMPARE(restored["tabs"], written["tabs"]);
        QCOMPARE(restored["visibleTabCount"].toInt(), 1);
        const auto tab = restored["tabs"].toArray().first().toObject();
        QCOMPARE(tab["name"].toString(), QString("Saved desk"));
        QCOMPARE(SplitTree::fromJson(tab["tree"].toObject()).allLeaves().size(), 2);
    }
    void releasingOutsideDetachesAndClosingTheWindowReleasesItsConnection() {
        const int id = app->open("alpha");
        auto* source = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id);
        QVERIFY(DesktopTestHarness::drag(source, {15, 10}, app->window(), {1200, 900}));
        QVERIFY(!ChatTabManager::instance()->tab(id));
        auto* windows = WindowManager::instance();
        QCOMPARE(windows->windows().size(), 1);
        auto* detached = windows->windows().first();
        QCOMPARE(detached->tabChatWidget()->tabCount(), 1);
        detached->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(windows->windows().size(), 0);
        QTRY_VERIFY(!ChatConnectionManager::instance()->getConnection({PlatformType::Twitch, "alpha", 0}));
    }
};
QTEST_MAIN(TestSplitPaneWorkflow)
#include "test_split_pane_workflow.moc"
