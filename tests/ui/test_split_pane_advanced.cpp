#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "ui/split/split_pane.h"

class TestSplitPaneAdvanced : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void nestedSplitsBuildTheRealPaneHierarchy() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        const auto first = manager->tab(id)->splitTree.rootId();
        manager->addPaneToTab(id, {PlatformType::Twitch, "bravo", 0}, "bravo", first, SplitDirection::Horizontal, false);
        manager->addPaneToTab(id, {PlatformType::Twitch, "charlie", 0}, "charlie", first, SplitDirection::Vertical, false);
        manager->setActiveTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 3);
        manager->removePaneFromTab(id, first);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 2);
        QCOMPARE(manager->tab(id)->splitTree.allLeaves().size(), 2);
    }
    void replacingAConnectionRebuildsTheDisplayedPane() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->replacePaneInTab(id, manager->tab(id)->splitTree.rootId(),
                                  {PlatformType::Twitch, "bravo", 0}, "bravo");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto panes = app->tabs()->splitContainer()->findChildren<SplitPane*>();
        QCOMPARE(panes.size(), 1);
        QCOMPARE(panes.first()->connectionKey().channelId, QString("bravo"));
        QCOMPARE(app->tabs()->tabBar()->connectionKeyForTab(id).channelId, QString("bravo"));
    }
};
QTEST_MAIN(TestSplitPaneAdvanced)
#include "test_split_pane_advanced.moc"
