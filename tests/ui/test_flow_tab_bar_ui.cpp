#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "services/mention_detector.h"

class TestFlowTabBarUI : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    ChatTabManager* manager() { return ChatTabManager::instance(); }
    FlowTabBar* bar() { return app->tabs()->tabBar(); }
    void setColor(int accountId, const QColor& color) {
        auto account = AccountDao().getAccountById(accountId);
        account.color = color;
        QVERIFY(AccountManager::instance()->saveAccount(account));
    }
    // Opens alpha and bravo in one tab, each with its own account
    int openCombined(int firstAccount, int secondAccount, const QString& second = "bravo") {
        const int id = app->open("alpha", firstAccount);
        manager()->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, second, secondAccount}), second,
                                manager()->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        return id;
    }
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
            app->tabs()->splitContainer()->splitTree().rootId())->view.channel.channelId, QString("alpha"));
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
    void theSelectedTabHasNoBoxAroundIt() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        auto* bar = app->tabs()->tabBar();
        bar->setCurrentTab(first);
        auto corner = [bar](int id) {
            auto* tab = DesktopTestHarness::tabHandle(bar, id);
            return bar->grab(tab->geometry()).toImage().pixelColor(0, tab->height() / 2);
        };
        QCOMPARE(corner(first), corner(second));
    }
    void namesAreFoundAsWholeWordsOnly() {
        QVERIFY(MentionDetector::containsName("@Viewer hi", "viewer"));
        QVERIFY(MentionDetector::containsName("hi viewer, welcome", "viewer"));
        QVERIFY(MentionDetector::containsName("viewers and viewer", "viewer"));
        QVERIFY(!MentionDetector::containsName("42 viewers", "viewer"));
        QVERIFY(!MentionDetector::containsName("my_viewer", "viewer"));
        QVERIFY(!MentionDetector::containsName("hello", "viewer"));
    }
    void aBackgroundTabShowsNewMessagesAndMentionsUntilItIsOpened() {
        const int account = app->addAccount("viewer");
        const int first = app->open("alpha", account);
        const int second = app->open("bravo", account);
        QTRY_VERIFY(app->connected("alpha", account) && app->connected("bravo", account));
        QCOMPARE(bar()->tabActivity(first), TabActivity::None);

        app->publish("bravo", "hello");
        app->publish("alpha", "hello");
        QTRY_COMPARE(bar()->tabActivity(first), TabActivity::Messages);
        QCOMPARE(bar()->tabActivity(second), TabActivity::None);
        app->publish("alpha", "hi @Viewer");
        QTRY_COMPARE(bar()->tabActivity(first), TabActivity::Mention);
        app->publish("alpha", "and again hello");
        QTest::qWait(100);
        QCOMPARE(bar()->tabActivity(first), TabActivity::Mention);

        QTest::mouseClick(DesktopTestHarness::tabHandle(bar(), first), Qt::LeftButton, Qt::NoModifier, {10, 10});
        QCOMPARE(bar()->tabActivity(first), TabActivity::None);
        manager()->setActiveTab(second);
        QCOMPARE(bar()->tabActivity(first), TabActivity::None);
    }
    void eachChannelNameIsUnderlinedInItsAccountsColor() {
        const int one = app->addAccount("one");
        const int two = app->addAccount("two");
        setColor(one, Qt::red);
        setColor(two, Qt::blue);
        const int id = openCombined(one, two);

        auto line = bar()->tabUnderline(id);
        QCOMPARE(line.size(), 2);
        QCOMPARE(line[0].color, QColor(Qt::red));
        QCOMPARE(line[1].color, QColor(Qt::blue));
        QVERIFY(line[1].x > line[0].x + line[0].width);

        manager()->setTabCustomName(id, "My desk");
        line = bar()->tabUnderline(id);
        QCOMPARE(line.size(), 2);
        QVERIFY(line[1].x > line[0].x + line[0].width);

        setColor(two, Qt::green);
        QCOMPARE(bar()->tabUnderline(id).value(1).color, QColor(Qt::green));
    }
    void closingAPaneDropsItsAccountFromTabAndSidebar() {
        const int one = app->addAccount("one");
        const int two = app->addAccount("two");
        setColor(one, Qt::red);
        setColor(two, Qt::blue);
        const int id = openCombined(one, two, "alpha");
        auto openAccounts = [] { return ChannelStore::instance()->channel({PlatformType::Twitch, "alpha"})->openAccountIds; };
        QCOMPARE(openAccounts(), (QSet<int>{one, two}));

        auto* container = app->tabs()->splitContainer();
        container->removePaneByNodeId(container->splitTree().allLeaves().first());
        const auto line = bar()->tabUnderline(id);
        QCOMPARE(line.size(), 1);
        QCOMPARE(line[0].color, QColor(Qt::blue));
        QCOMPARE(openAccounts(), QSet<int>{two});
        QCOMPARE(bar()->tabName(id), QString("alpha"));
        QVERIFY(manager()->getTabsUsingAccount(one).isEmpty());
        QCOMPARE(manager()->getTabsUsingAccount(two), QList<int>{id});
    }
    void removingAnAccountOnlyChangesTheChatsThatUseIt() {
        const int one = app->addAccount("one");
        const int two = app->addAccount("two");
        const int id = openCombined(one, two);
        QCOMPARE(manager()->getTabsUsingAccount(two), QList<int>{id});
        manager()->setAccountToAnonymous(id, two);
        const auto views = manager()->tab(id)->splitTree.views();
        QCOMPARE(views.size(), 2);
        QCOMPARE(views[0].channel.accountId, one);
        QCOMPARE(views[1].channel.accountId, 0);
        QCOMPARE(app->tabs()->paneTitles(), (QStringList{"alpha", "bravo"}));
    }
    void theSidebarButtonsStayInFrontWhenTabsMove() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        bar()->setCollapsedButtonsVisible(true);
        manager()->moveTab(second, 0);
        QTest::qWait(50);
        auto* expand = bar()->findChild<QPushButton*>("expandSidebar");
        QVERIFY(expand && expand->isVisible());
        for (int id : {first, second})
            QVERIFY(!DesktopTestHarness::tabHandle(bar(), id)->geometry().intersects(expand->geometry()));
        bar()->setCollapsedButtonsVisible(false);
    }
};
QTEST_MAIN(TestFlowTabBarUI)
#include "test_flow_tab_bar_ui.moc"
