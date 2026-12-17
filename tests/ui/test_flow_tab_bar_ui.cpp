#include <QtTest>
#include "helpers/desktop_test_harness.h"

class TestFlowTabBarUI : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void clickingARealTabChangesTheDisplayedConnection() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        auto* bar = app->tabs()->tabBar();
        QTest::mouseClick(DesktopTestHarness::tabHandle(bar, first), Qt::LeftButton, Qt::NoModifier, {10, 10});
        QCOMPARE(bar->currentTabId(), first);
        QCOMPARE(ChatTabManager::instance()->activeTabId(), first);
        QCOMPARE(app->tabs()->splitContainer()->splitTree().node(
            app->tabs()->splitContainer()->splitTree().rootId())->connectionKey.channelId, QString("alpha"));
        QVERIFY(DesktopTestHarness::tabHandle(bar, second));
    }
    void namingReorderingAndClosingOperateOnApplicationTabs() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        auto* manager = ChatTabManager::instance();
        manager->setTabCustomName(first, "My desk");
        QCOMPARE(app->tabs()->tabBar()->tabName(first), QString("My desk"));
        manager->moveTab(second, 0);
        QCOMPARE(app->tabs()->tabBar()->tabIds().first(), second);
        manager->closeTab(first);
        QCOMPARE(app->tabs()->tabCount(), 1);
        QTRY_VERIFY(!DesktopTestHarness::tabHandle(app->tabs()->tabBar(), first) ||
                !DesktopTestHarness::tabHandle(app->tabs()->tabBar(), first)->isVisible());
    }
    void onlyTheSelectedTabHasAFilledBackground() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        auto* bar = app->tabs()->tabBar();
        bar->setCurrentTab(first);
        auto background = [bar](int id) {
            auto* tab = DesktopTestHarness::tabHandle(bar, id);
            return bar->grab(tab->geometry()).toImage().pixelColor(4, tab->height() / 2);
        };
        QTRY_COMPARE(background(first), QColor("#2d2d35"));
        QVERIFY(background(second) != background(first));
    }
};
QTEST_MAIN(TestFlowTabBarUI)
#include "test_flow_tab_bar_ui.moc"
