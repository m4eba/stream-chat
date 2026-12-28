#include <QtTest>
#include <QMenu>
#include "vod_fixture.h"
#include "services/window_manager.h"
#include "ui/chat_window.h"
#include "ui/full_screen.h"
#include "ui/player/stream_player_window.h"
#include "vod/chat_replay.h"
#include "vod/vod_session.h"
#include "vod/vod_views.h"

class TestVodChatButton : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static ViewKey playerView(const QString& id) { return VodViews::player(PlatformType::Twitch, "alpha", id); }
    static ViewKey chatView(const QString& id) { return VodViews::chat(PlatformType::Twitch, "alpha", id); }
    static ViewKey bravo() { return ViewKey::chat({PlatformType::Twitch, "bravo", 0}); }

    // In a window of its own, with its chat in a tab
    static PlayerCellWidget* play(const QString& id, double seconds)
    {
        auto* manager = StreamPlayerManager::instance();
        manager->openVod(VodFixture::twitchVod(id), seconds);
        auto* cell = manager->windows().last()->cellAt(0, 0);
        VodFixture::sendPlaylist(cell, id);
        return cell;
    }
    // In a tab
    static PlayerCellWidget* playInPane(TabChatWidget* tabs, const QString& id)
    {
        // Chat windows build the panes of a new tab twice
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* cell = tabs->splitContainer()->findChild<PlayerCellWidget*>();
        if (cell) VodFixture::sendPlaylist(cell, id);
        return cell;
    }
    static void click(PlayerCellWidget* cell)
    {
        cell->showControls();
        QTest::mouseClick(cell->findChild<QPushButton*>("vodChatButton"), Qt::LeftButton);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    static int chatTabs(const QString& id) { return ChatTabManager::instance()->findVisibleTabs(chatView(id)).size(); }
    static QList<ViewKey> panes(TabChatWidget* tabs) { return tabs->splitContainer()->splitTree().views(); }

private slots:
    void initTestCase()
    {
        app = std::make_unique<DesktopTestHarness>();
        VodFixture::serve(*app);
    }
    void cleanup() { app->clear(); }

    void aClosedChatOpensAgainWhereThePlayerIs()
    {
        auto* cell = play("10", 1.6);
        auto* player = cell->findChild<StreamPlayer*>();
        auto* manager = ChatTabManager::instance();
        manager->closeTab(manager->findVisibleTabs(chatView("10")).value(0));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!ChatReplay::find(chatView("10")));

        QSignalSpy restarted(player, &StreamPlayer::recordingStarted);
        QSignalSpy sought(VodSession::get(PlatformType::Twitch, "10").get(), &VodSession::seeked);
        const double position = player->recordingPosition();
        click(cell);
        QCOMPARE(manager->findVisibleTabs(chatView("10")), QList<int>{manager->activeTabId()});
        QCOMPARE(app->tabs()->currentTabId(), manager->activeTabId());

        // It has what was written until now, and goes on with the player
        const auto chat = ChatReplay::find(chatView("10"));
        QVERIFY(chat);
        QTRY_VERIFY(chat->messages().size() >= 2);
        QCOMPARE(chat->messages()[0].rawContent(), "message 0");
        QVERIFY(chat->messages().size() <= player->recordingPosition() + 1);
        const auto shown = chat->messages().size();
        QTRY_VERIFY(chat->messages().size() > shown);
        cell->findChild<QPushButton*>("playPauseButton")->click();
        QCOMPARE(chat->session()->state(), VodSession::State::Paused);

        QVERIFY(player->recordingPosition() > position);
        QCOMPARE(restarted.count(), 0);
        QCOMPARE(sought.count(), 0);
    }
    void anOpenChatIsShownInsteadOfASecondOne()
    {
        auto* cell = play("11", 0);
        auto* manager = ChatTabManager::instance();
        const int chat = manager->activeTabId();
        app->open("bravo");
        QVERIFY(manager->activeTabId() != chat);
        for (int i = 0; i < 2; ++i) {
            click(cell);
            QCOMPARE(manager->activeTabId(), chat);
            QCOMPARE(chatTabs("11"), 1);
        }
    }
    void aChatInAnotherWindowIsShownThere()
    {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(chatView("12"), "alpha");
        window->openView(bravo(), "bravo");
        auto* cell = play("12", 0);
        QCOMPARE(panes(window->tabChatWidget()), QList<ViewKey>{bravo()});  // Only the button switches the tab

        click(cell);
        QCOMPARE(panes(window->tabChatWidget()), QList<ViewKey>{chatView("12")});
        QCOMPARE(window->tabChatWidget()->tabCount(), 2);
        QCOMPARE(chatTabs("12"), 0);
    }
    void aPlayerInAPaneGetsTheChatBesideIt_data()
    {
        QTest::addColumn<bool>("isInMainWindow");
        QTest::addColumn<bool>("isOpenInAnotherTab");
        QTest::newRow("main window, closed") << true << false;
        QTest::newRow("main window, other tab") << true << true;
        QTest::newRow("chat window, closed") << false << false;
        QTest::newRow("chat window, other tab") << false << true;
    }
    void aPlayerInAPaneGetsTheChatBesideIt()
    {
        QFETCH(bool, isInMainWindow);
        QFETCH(bool, isOpenInAnotherTab);
        const auto session = VodSession::get(PlatformType::Twitch, "13");
        session->setVod(VodFixture::twitchVod("13"));
        session->seek(0);
        ChatWindow* window = isInMainWindow ? nullptr : WindowManager::instance()->createWindow();
        if (window) window->show();
        auto* tabs = window ? window->tabChatWidget() : app->tabs();
        const auto open = [&](const ViewKey& view) {
            if (window) window->openView(view, "alpha");
            else ChatTabManager::instance()->openView(view, "alpha");
        };
        if (isOpenInAnotherTab) open(chatView("13"));
        open(playerView("13"));
        const int count = tabs->tabCount();

        // Another tab would stop the player
        QPointer<PlayerCellWidget> cell = playInPane(tabs, "13");
        QVERIFY(cell);
        QSignalSpy restarted(cell->findChild<StreamPlayer*>(), &StreamPlayer::recordingStarted);
        for (int i = 0; i < 2; ++i) {
            click(cell);
            QCOMPARE(panes(tabs), (QList<ViewKey>{playerView("13"), chatView("13")}));
            QCOMPARE(tabs->tabCount(), isOpenInAnotherTab ? count - 1 : count);
            QCOMPARE(chatTabs("13"), window ? 0 : 1);
            QVERIFY(cell && cell->isVisible() && cell->isPlaying());
        }
        QTRY_VERIFY(!ChatReplay::find(chatView("13"))->messages().isEmpty());
        QCOMPARE(restarted.count(), 0);
    }
    void anotherTimeOfAVodInAPaneKeepsItsTab_data()
    {
        QTest::addColumn<bool>("isOpenInAnotherTab");
        QTest::newRow("closed") << false;
        QTest::newRow("other tab") << true;
    }
    void anotherTimeOfAVodInAPaneKeepsItsTab()
    {
        QFETCH(bool, isOpenInAnotherTab);
        auto* manager = ChatTabManager::instance();
        if (isOpenInAnotherTab) manager->openView(chatView("17"), "alpha");
        const int tab = manager->openView(playerView("17"), "alpha");
        QPointer<PlayerCellWidget> cell = playInPane(app->tabs(), "17");
        QVERIFY(cell);

        // Like a click in the list of VODs
        StreamPlayerManager::instance()->openVod(VodFixture::twitchVod("17"), 3);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(manager->activeTabId(), tab);
        QCOMPARE(panes(app->tabs()), (QList<ViewKey>{playerView("17"), chatView("17")}));
        QCOMPARE(chatTabs("17"), 1);
        QVERIFY(StreamPlayerManager::instance()->windows().isEmpty());
        QVERIFY(cell && cell->isVisible());
        QTRY_VERIFY(cell->findChild<StreamPlayer*>()->recordingPosition() >= 3);
    }
    void onlyTheChatLeavesATabWithMore()
    {
        auto* manager = ChatTabManager::instance();
        const int mixed = app->open("bravo");
        manager->addPaneToTab(mixed, chatView("14"), "alpha", manager->tab(mixed)->splitTree.rootId(),
                              SplitDirection::Horizontal, false);
        QCOMPARE(chatTabs("14"), 1);
        const int tab = manager->openView(playerView("14"), "alpha");
        auto* cell = playInPane(app->tabs(), "14");
        QVERIFY(cell);
        click(cell);
        QCOMPARE(manager->tab(mixed)->splitTree.views(), QList<ViewKey>{bravo()});
        QCOMPARE(manager->findVisibleTabs(chatView("14")), QList<int>{tab});
    }
    void fullScreenEndsIfItWouldCoverTheChat()
    {
        auto* cell = play("15", 0);
        FullScreen::toggle(cell->window());
        QTRY_VERIFY(cell->window()->isFullScreen());
        click(cell);
        QTRY_VERIFY(!cell->window()->isFullScreen());
        QVERIFY(cell->isPlaying());
    }
    void smallPlayersHaveItInTheirMenu()
    {
        auto* cell = play("16", 0);
        auto* manager = ChatTabManager::instance();
        manager->closeTab(manager->activeTabId());
        const auto action = [&] {
            cell->showControls();
            cell->findChild<QPushButton*>("playerSettings")->click();
            auto* menu = cell->findChild<QMenu*>("playerSettingsMenu");
            auto* action = menu->findChild<QAction*>("playerShowChat");
            menu->close();
            return action;
        };
        QVERIFY(!action());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        cell->window()->resize(200, 180);
        QTRY_VERIFY(cell->findChild<QPushButton*>("vodChatButton")->isHidden());
        auto* showChat = action();
        QVERIFY(showChat);
        showChat->trigger();
        QCOMPARE(chatTabs("16"), 1);
    }
    void liveStreamsDontHaveIt()
    {
        PlayerCellWidget live(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        QVERIFY(!live.findChild<QPushButton*>("vodChatButton"));
    }
};

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    TestVodChatButton test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_vod_chat_button.moc"
