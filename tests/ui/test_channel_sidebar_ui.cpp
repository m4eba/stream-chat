#include <QtTest>
#include <QSplitter>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "ui/channel_sidebar.h"

class TestChannelSidebarUI : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    ChannelTileWidget* tile(const QString& name) {
        for (auto* tile : app->window()->findChildren<ChannelTileWidget*>())
            if (tile->channelName() == name) return tile;
        return nullptr;
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void storeChangesUpdateTheActualTile() {
        app->open("alpha");
        auto* channel = tile("alpha");
        QVERIFY(channel);
        const ChannelKey key{PlatformType::Twitch, "alpha"};
        ChannelStore::instance()->setLiveStatus(key, true, 123);
        QVERIFY(channel->isLive());
        ChannelStore::instance()->setFavorite(key, true);
        QVERIFY(channel->isFavorite());
        ChannelStore::instance()->setLiveStatus(key, false, 0);
        QVERIFY(!channel->isLive());
    }
    void deletingAChannelRemovesItsSidebarTile() {
        app->open("alpha");
        QVERIFY(tile("alpha"));
        ChannelStore::instance()->removeChannel({PlatformType::Twitch, "alpha"});
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!tile("alpha"));
    }
    void singleClickOpensTheChannelOnce() {
        ChannelStore::instance()->addChannel({PlatformType::Twitch, "alpha"}, "alpha", "alpha");
        QCOMPARE(app->tabs()->tabCount(), 0);
        QTest::mouseClick(tile("alpha"), Qt::LeftButton, Qt::NoModifier, {100, 20});
        QCOMPARE(app->tabs()->tabCount(), 1);
        QTest::mouseDClick(tile("alpha"), Qt::LeftButton, Qt::NoModifier, {100, 20});
        QCOMPARE(app->tabs()->tabCount(), 1);
    }
    void clickingASecondChannelSwitchesToItsTab() {
        const int first = app->open("alpha");
        const int second = app->open("bravo");
        QTest::mouseClick(tile("alpha"), Qt::LeftButton, Qt::NoModifier, {100, 20});
        QCOMPARE(app->tabs()->tabBar()->currentTabId(), first);
        QTest::mouseClick(tile("bravo"), Qt::LeftButton, Qt::NoModifier, {100, 20});
        QCOMPARE(app->tabs()->tabBar()->currentTabId(), second);
    }
    void releasingOutsideTheTileDoesNotOpenIt() {
        ChannelStore::instance()->addChannel({PlatformType::Twitch, "alpha"}, "alpha", "alpha");
        QTest::mousePress(tile("alpha"), Qt::LeftButton, Qt::NoModifier, {100, 20});
        QTest::mouseRelease(tile("alpha"), Qt::LeftButton, Qt::NoModifier, {100, 200});
        QCOMPARE(app->tabs()->tabCount(), 0);
    }
    void storedFavoritesShowInANewSidebar() {
        const ChannelKey key{PlatformType::Twitch, "alpha"};
        ChannelStore::instance()->addChannel(key, "alpha", "alpha");
        ChannelStore::instance()->setFavorite(key, true);
        ChannelSidebar restarted;
        restarted.initialize();
        QVERIFY(restarted.findChild<ChannelTileWidget*>()->isFavorite());
        QVERIFY(DesktopTestHarness::button(&restarted, "★ 1"));
    }
    void theWindowKeepsTheSidebarWideEnough() {
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        auto* splitter = qobject_cast<QSplitter*>(sidebar->parentWidget());
        QVERIFY(splitter);
        splitter->setSizes({1, 2000});
        QTRY_COMPARE(sidebar->width(), sidebar->minimumSizeHint().width());
        sidebar->setState(SidebarState::IconsOnly);
        QTRY_VERIFY(sidebar->width() < 100);
        sidebar->setState(SidebarState::Full);
        QTRY_VERIFY(sidebar->width() >= sidebar->minimumSizeHint().width());
        QVERIFY(sidebar->minimumSizeHint().width() >= 240);
    }
    void everythingFitsAtTheNarrowestWidth() {
        for (int i = 0; i < 100; ++i) {
            const QString name = QString("a_very_long_channel_name_%1").arg(i);
            ChannelStore::instance()->addChannel({PlatformType::Twitch, name}, name, name);
        }
        ChannelSidebar sidebar;
        sidebar.initialize();
        for (int i = 0; i < 100; ++i) {
            const QString name = QString("a_very_long_channel_name_%1").arg(i);
            ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, name}, i % 2, 123456);
        }
        sidebar.resize(1, 600);
        sidebar.show();
        QVERIFY(QTest::qWaitForWindowExposed(&sidebar));
        QCOMPARE(sidebar.width(), sidebar.minimumSizeHint().width());
        QVERIFY(sidebar.width() < sidebar.maximumWidth());
        for (auto* button : sidebar.findChildren<QPushButton*>()) {
            if (!button->isVisible()) continue;
            QVERIFY2(button->mapTo(&sidebar, button->rect().bottomRight()).x() < sidebar.width(),
                     qPrintable(button->text() + button->toolTip()));
            if (!button->text().isEmpty())
                QVERIFY2(button->width() >= button->sizeHint().width(), qPrintable(button->text()));
        }
    }
};
QTEST_MAIN(TestChannelSidebarUI)
#include "test_channel_sidebar_ui.moc"
