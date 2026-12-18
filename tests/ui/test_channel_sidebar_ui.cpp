#include <QtTest>
#include <QBuffer>
#include <QMenu>
#include <QSplitter>
#include <QTimer>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "services/account_manager.h"
#include "ui/channel_sidebar.h"
#include "ui/play_button.h"
#include "ui/stream_preview.h"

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
    void theFilterIsKeptForTheNextStart() {
        for (const QString name : {"alpha", "bravo"})
            ChannelStore::instance()->addChannel({PlatformType::Twitch, name}, name, name);
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "alpha"}, true, 5);
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        DesktopTestHarness::button(sidebar, "Live 1")->click();

        ChannelSidebar restarted;
        restarted.initialize();
        restarted.updateChannelInfo({PlatformType::Twitch, "alpha"}, {}, true, 5);  // The first status check
        auto* live = DesktopTestHarness::button(&restarted, "Live 1");
        auto* all = DesktopTestHarness::button(&restarted, "All 2");
        QVERIFY(live && live->isChecked());
        QVERIFY(all && !all->isChecked());
        for (auto* tile : restarted.findChildren<ChannelTileWidget*>())
            QCOMPARE(tile->isHidden(), tile->channelName() != "alpha");

        DesktopTestHarness::button(sidebar, "All 2")->click();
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
    void theArrowCollapsesAndExpandsTheSidebar() {
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        auto button = [sidebar](const QString& toolTip) -> QPushButton* {
            for (auto* button : sidebar->findChildren<QPushButton*>())
                if (button->toolTip() == toolTip && button->isVisible()) return button;
            return nullptr;
        };
        QVERIFY(button("Collapse sidebar"));
        button("Collapse sidebar")->click();
        QCOMPARE(sidebar->state(), SidebarState::IconsOnly);
        QVERIFY(button("Expand sidebar"));
        button("Expand sidebar")->click();
        QCOMPARE(sidebar->state(), SidebarState::Full);

        // The same arrow makes it smaller again, until only the tab bar's buttons are left
        auto* arrow = button("Collapse sidebar");
        QCOMPARE(arrow->geometry().center().y(), arrow->parentWidget()->rect().center().y());
        arrow->click();
        QTest::qWait(50);
        QCOMPARE(button("Hide sidebar"), arrow);
        QVERIFY(qAbs(arrow->mapTo(sidebar, arrow->rect().center()).x()
                     - button("Expand sidebar")->mapTo(sidebar, button("Expand sidebar")->rect().center()).x()) <= 1);
        arrow->click();
        QCOMPARE(sidebar->state(), SidebarState::Collapsed);
        auto* expand = app->tabs()->tabBar()->findChild<QPushButton*>("expandSidebar");
        QVERIFY(expand->isVisible());
        expand->click();
        QCOMPARE(sidebar->state(), SidebarState::Full);
        QVERIFY(!expand->isVisible());
    }
    void theMenuOpensAnAnonymousChatNextToTheAccountsChat() {
        const int account = app->addAccount("viewer");
        app->open("alpha", account);
        QStringList offered;
        QTimer::singleShot(100, this, [&offered] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            auto* accounts = menu ? menu->findChild<QMenu*>("openChatAs") : nullptr;
            if (!accounts) return;
            for (auto* action : accounts->actions()) offered << action->text();
            QTest::keyClick(menu, Qt::Key_Down);
            QTest::keyClick(menu, Qt::Key_Right);
            QTest::keyClick(accounts, Qt::Key_Down);
            QTest::keyClick(accounts, Qt::Key_Return);
        });
        QTimer::singleShot(3000, this, [] {
            while (auto* popup = QApplication::activePopupWidget()) popup->close();
        });
        QContextMenuEvent event(QContextMenuEvent::Mouse, {50, 20}, tile("alpha")->mapToGlobal(QPoint(50, 20)));
        QApplication::sendEvent(tile("alpha"), &event);
        QCOMPARE(offered, QStringList({"viewer", "Anonymous (read-only)"}));
        QCOMPARE(app->tabs()->tabCount(), 2);
        QTRY_VERIFY(app->connected("alpha", 0));
        QVERIFY(app->connected("alpha", account));
    }
    void hoveringALiveChannelShowsItsTitle() {
        const ChannelKey live{PlatformType::Twitch, "alpha"}, offline{PlatformType::Twitch, "bravo"};
        ChannelStore::instance()->addChannel(live, "alpha", "alpha");
        ChannelStore::instance()->addChannel(offline, "bravo", "bravo");
        ChannelStore::instance()->setLiveStatus(live, true, 18400, "Chess", "Road to <b>2000</b>");
        auto* preview = app->window()->findChild<StreamPreview*>("streamPreview");
        QVERIFY(preview);

        preview->scheduleFor(tile("bravo"), offline);
        QTest::qWait(StreamPreview::SHOW_DELAY_MS + 100);
        QVERIFY(!preview->isVisible());

        preview->scheduleFor(tile("alpha"), live);
        QTRY_VERIFY(preview->isVisible());
        QCOMPARE(preview->findChild<QLabel*>("previewTitle")->text(), QString("Road to <b>2000</b>"));
        const auto details = preview->findChild<QLabel*>("previewDetails")->text();
        QVERIFY(details.contains("Chess") && details.contains("18.4K viewers"));

        tile("alpha")->findChild<PlayButton*>()->click();
        QVERIFY(!preview->isVisible());
    }
    void aPictureThatFailedToLoadIsTriedAgain() {
        const ChannelKey key{PlatformType::Twitch, "alpha"};
        const QUrl url("http://pictures.test/alpha.png");
        ChannelStore::instance()->addChannel(key, "alpha", "alpha", url);
        auto shown = [this]() {
            for (auto* label : tile("alpha")->findChildren<QLabel*>())
                if (!label->pixmap(Qt::ReturnByValue).isNull() && label->width() == 36) return true;
            return false;
        };
        QTRY_VERIFY(!app->httpRequests.filter("alpha.png").isEmpty());
        QTest::qWait(100);
        QVERIFY(!shown());

        QPixmap picture(40, 40);
        picture.fill(Qt::red);
        QBuffer png;
        picture.save(&png, "PNG");
        app->files.insert("/alpha.png", png.data());
        tile("alpha")->loadProfileImage(url);
        QTRY_VERIFY(shown());
    }
    void theIconStripStillShowsWhoIsLive() {
        auto* sidebar = app->window()->findChild<ChannelSidebar*>();
        for (const QString name : {"alpha", "bravo"})
            ChannelStore::instance()->addChannel({PlatformType::Twitch, name}, name, name);
        sidebar->setState(SidebarState::IconsOnly);
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "alpha"}, true, 5);
        auto dot = [this](const QString& name) { return tile(name)->findChild<QWidget*>("liveIndicator"); };
        QVERIFY(dot("alpha")->isVisible());
        QVERIFY(!dot("bravo")->isVisible());
        sidebar->setState(SidebarState::Full);
        QVERIFY(dot("alpha")->isVisible());
    }
};
QTEST_MAIN(TestChannelSidebarUI)
#include "test_channel_sidebar_ui.moc"
