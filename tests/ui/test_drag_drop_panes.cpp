#include <QtTest>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMenu>
#include <QTimer>
#include <QWindow>
#include "helpers/desktop_test_harness.h"
#include "player/stream_player.h"
#include "ui/player/stream_player_window.h"
#include "ui/player/player_cell_widget.h"
#include "ui/player/empty_cell_widget.h"
#include "ui/split/split_pane.h"
#include "ui/play_button.h"
#include "ui/channel_sidebar.h"
#include "services/channel_store.h"
#include "services/window_manager.h"
#include "ui/chat_window.h"

class TestDragDropPanes : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    Channel channel(const QString& name) { return Channel(name, name, name, PlatformType::Kick); }
    StreamPlayerWindow* player(const QString& name, const QPoint& pos) {
        auto* window = new StreamPlayerWindow;
        window->addStream(channel(name), PlatformType::Kick);
        window->setGeometry(QRect(pos, QSize(440, 360)));
        window->show();
        return window;
    }
    QLabel* label(PlayerCellWidget* cell) {
        QTest::mouseMove(cell, cell->rect().center());
        QTest::qWait(30);
        return cell->findChild<QLabel*>("playerChannelLabel");
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() {
        QList<QPointer<StreamPlayerWindow>> players;
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* player = qobject_cast<StreamPlayerWindow*>(widget)) players.append(player);
        for (const auto& player : players) if (player) delete player;
        app->clear();
    }
    void onlyOneLinkedPlayerHasSound() {
        // Own channels: the manager remembers linked ones for the whole run
        auto* first = player("linkFirst", {20, 20})->cellAt(0, 0);
        auto* secondWindow = player("linkSecond", {500, 20});
        auto* second = secondWindow->cellAt(0, 0);
        auto* third = player("linkThird", {1000, 20})->cellAt(0, 0);
        // In the settings menu; returns whether it was linked before
        const auto toggleLink = [](PlayerCellWidget* cell) {
            cell->findChild<QPushButton*>("playerSettings")->click();
            auto* menu = cell->findChild<QMenu*>("playerSettingsMenu");
            auto* link = menu->findChild<QAction*>("playerAutoMute");
            const bool wasLinked = link->isChecked();
            link->trigger();
            delete menu;
            return wasLinked;
        };
        for (auto* cell : {first, second, third}) QVERIFY(!cell->isInAutoMuteGroup());

        QVERIFY(!toggleLink(first));
        QVERIFY(first->isInAutoMuteGroup());
        QVERIFY(!first->isMuted());  // Nothing else is linked
        QVERIFY(!toggleLink(second));
        QVERIFY(second->isMuted());
        QVERIFY(!first->isMuted());

        second->findChild<QPushButton*>("persistentMuteIndicator")->click();
        QVERIFY(!second->isMuted());
        QVERIFY(first->isMuted());
        QVERIFY(!third->isMuted());  // Not linked

        second->setMuted(true);
        QVERIFY(!toggleLink(third));
        QVERIFY(!third->isMuted());  // No other linked one has sound

        // A new player of a linked channel, as after a tab switch, is linked too
        delete secondWindow;
        second = player("linkSecond", {500, 20})->cellAt(0, 0);
        QVERIFY(second->isInAutoMuteGroup());
        QVERIFY(second->isMuted());  // The third one has sound
        QVERIFY(toggleLink(second));
        QVERIFY(!second->isInAutoMuteGroup());

        // An offline stream has no sound to give way to
        emit third->findChild<KickVideoApi*>()->errorOccurred("Stream is offline");
        auto* fourth = player("linkFourth", {20, 400})->cellAt(0, 0);
        QVERIFY(!toggleLink(fourth));
        QVERIFY(!fourth->isMuted());
    }
    void aPlayerInATabCanMoveToAWindow() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        auto* container = app->tabs()->splitContainer();
        QPointer<SplitPane> chat(container->findChild<SplitPane*>());
        QVERIFY(chat);
        for (const QString& name : {"first", "second"}) {
            SplitTree tree = manager->tab(id)->splitTree;
            tree.setRootId(tree.createBranch(SplitDirection::Vertical, tree.rootId(),
                                             tree.createLeaf(ViewKey::video({PlatformType::Kick, name, 0}))));
            manager->setSplitTree(id, tree);
        }
        const auto paneOf = [container](const QString& name) -> SplitPane* {
            for (auto* pane : container->findChildren<SplitPane*>())
                if (pane->view().isVideo() && pane->view().channel.channelId == name) return pane;
            return nullptr;
        };
        QVERIFY(paneOf("first") && paneOf("second"));
        QPointer<PlayerCellWidget> moving(paneOf("first")->findChild<PlayerCellWidget*>());
        QPointer<PlayerCellWidget> staying(paneOf("second")->findChild<PlayerCellWidget*>());
        moving->setInAutoMuteGroup(true);

        auto* button = paneOf("first")->findChild<QPushButton*>("panePopOut");
        QVERIFY(button);
        button->click();
        QTRY_VERIFY(!paneOf("first"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(manager->tab(id)->splitTree.allLeaves().size(), 2);

        // Nobody was created again
        const auto windows = StreamPlayerManager::instance()->windows();
        QCOMPARE(windows.size(), 1);
        QVERIFY(moving);
        QCOMPARE(windows.first()->cellAt(0, 0), moving.data());
        QCOMPARE(moving->window(), windows.first());
        QTRY_VERIFY(moving->isVisible());
        QVERIFY(!moving->isEmbedded());
        QVERIFY(moving->isInAutoMuteGroup());
        QVERIFY(staying && staying->isVisible());
        QCOMPARE(paneOf("second")->findChild<PlayerCellWidget*>(), staying.data());
        QVERIFY(chat && chat->isVisible());

        // And its close button works there
        moving->findChild<QPushButton*>("closeButton")->click();
        QTRY_VERIFY(StreamPlayerManager::instance()->windows().isEmpty());
        QTRY_VERIFY(!moving);
    }
    void aWindowStaysWhenItGetsItsFirstPlayer_data() {
        QTest::addColumn<bool>("isMainWindow");
        QTest::newRow("main window") << true;
        QTest::newRow("chat window") << false;
    }
    void aWindowStaysWhenItGetsItsFirstPlayer() {
        QFETCH(bool, isMainWindow);
        // Other tests may already have shown a player in the main one
        std::unique_ptr<MainWindow> fresh;
        QWidget* window = nullptr;
        if (isMainWindow) {
            app->open("alpha");
            fresh = std::make_unique<MainWindow>();
            window = fresh.get();
        } else {
            auto* chat = WindowManager::instance()->createWindow();
            chat->openPane(ViewKey::chat({PlatformType::Twitch, "alpha", 0}), "alpha");
            window = chat;
        }
        window->setGeometry(20, 20, 900, 700);
        window->show();
        window->raise();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* source = player("source", {1000, 100});
        QVERIFY(QTest::qWaitForWindowExposed(source));

        const WId id = window->winId();
        auto* pane = window->findChild<SplitPane*>();
        auto* handle = label(source->cellAt(0, 0));
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), pane, {pane->width() - 30, pane->height() / 2}));
        QTRY_VERIFY(window->findChild<PlayerCellWidget*>());
        QVERIFY(window->findChild<PlayerCellWidget*>()->isVisible());
        QCOMPARE(window->winId(), id);  // A new one flickers
    }
    void playersAreNotOnTopOfDialogs() {
        auto* window = player("covering", {100, 100});
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto isOnTop = [window] { return window->windowHandle()->flags().testFlag(Qt::WindowStaysOnTopHint); };
        QVERIFY(isOnTop());
        QDialog dialog(app->window());
        dialog.setModal(true);
        dialog.show();
        QTRY_VERIFY(!isOnTop());
        QVERIFY(window->isVisible());
        dialog.close();
        QTRY_VERIFY(isOnTop());
    }
    void muteIndicatorLeavesTheCloseButtonFree() {
        auto* window = player("muted", {100, 100});
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* cell = window->cellAt(0, 0);
        ChannelStore::instance()->addChannel({PlatformType::Kick, "muted"}, "muted", "muted");
        ChannelStore::instance()->setLiveStatus({PlatformType::Kick, "muted"}, true, 10, "",
                                                QString("A long title ").repeated(20));
        cell->setMuted(true);
        label(cell);  // Shows the controls
        const auto area = [cell](const QString& name) {
            auto* widget = cell->findChild<QWidget*>(name);
            return QRect(widget->mapTo(cell, QPoint()), widget->size());
        };
        auto* close = cell->findChild<QPushButton*>("closeButton");
        QVERIFY(close->isVisible());
        QVERIFY(cell->findChild<QLabel*>("playerStreamTitle")->isVisible());
        QVERIFY(cell->rect().contains(area("persistentMuteIndicator")));
        QVERIFY(!area("persistentMuteIndicator").intersects(area("closeButton")));
        QVERIFY(!area("persistentMuteIndicator").intersects(area("playerStreamTitle")));
        QCOMPARE(cell->childAt(area("closeButton").center()), close);

        cell->setEmbeddedMode(true);  // Without a close button
        QCOMPARE(area("persistentMuteIndicator").right(), cell->width() - 9);
    }
    void playerLabelCopiesIntoEachGridEdge_data() {
        QTest::addColumn<int>("zone");
        QTest::newRow("right") << 0;
        QTest::newRow("bottom") << 1;
        QTest::newRow("left") << 2;
        QTest::newRow("top") << 3;
    }
    void playerLabelCopiesIntoEachGridEdge() {
        QFETCH(int, zone);
        auto* target = player("target", {1100, 30});
        auto* source = player("source", {1100, 500});
        QVERIFY(QTest::qWaitForWindowExposed(source));
        QPointer<PlayerCellWidget> sourceCell(source->cellAt(0, 0));
        auto* handle = label(sourceCell);
        QVERIFY(handle);
        auto* destination = target->cellAt(0, 0);
        const auto originalGeometry = source->geometry();
        QSignalSpy movedOut(sourceCell, &PlayerCellWidget::draggedOut);
        QPoint point(destination->width() / 2, destination->height() / 2);
        if (zone == 0) point.setX(destination->width() - 40);
        if (zone == 1) point.setY(destination->height() - 40);
        if (zone == 2) point.setX(40);
        if (zone == 3) point.setY(40);
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), destination, point));
        QCOMPARE(target->columns(), zone % 2 == 0 ? 2 : 1);
        QCOMPARE(target->rows(), zone % 2 == 1 ? 2 : 1);
        const int row = zone == 1 ? 1 : 0;
        const int col = zone == 0 ? 1 : 0;
        QVERIFY(target->cellAt(row, col));
        QCOMPARE(target->cellAt(row, col)->channel().id(), QString("source"));
        QVERIFY(sourceCell);
        QCOMPARE(source->cellAt(0, 0), sourceCell.data());
        QCOMPARE(source->geometry(), originalGeometry);
        QCOMPARE(movedOut.count(), 0);
    }
    void channelTabDropKeepsTheOriginalChatAndConnection() {
        const int id = app->open("alpha");
        auto* source = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id);
        auto* target = player("target", {1100, 30});
        QVERIFY(QTest::qWaitForWindowExposed(target));
        QPointer<QWidget> original(source);
        const auto originalTree = ChatTabManager::instance()->tab(id)->splitTree.toJson();
        auto* destination = target->cellAt(0, 0);
        QVERIFY(DesktopTestHarness::drag(source, {15, 10}, destination, destination->rect().center()));
        QCOMPARE(target->cellAt(0, 0)->channel().id(), QString("alpha"));
        QVERIFY(original);
        QCOMPARE(app->tabs()->tabCount(), 1);
        QVERIFY(ChatTabManager::instance()->tab(id));
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.toJson(), originalTree);
        QTRY_VERIFY(app->connected("alpha"));
    }
    void sidebarPlayButtonCanBeDraggedOntoAChat() {
        const int id = app->open("alpha");
        ChannelStore::instance()->addChannel({PlatformType::Kick, "stream"}, "stream", "stream");
        ChannelStore::instance()->setLiveStatus({PlatformType::Kick, "stream"}, true, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        PlayButton* button = nullptr;
        for (auto* tile : app->window()->findChildren<ChannelTileWidget*>())
            if (tile->channelName() == "stream") button = tile->findChild<PlayButton*>();
        QTRY_VERIFY(button && button->isVisible());
        QSignalSpy clicked(button, &QPushButton::clicked);
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QVERIFY(DesktopTestHarness::drag(button, button->rect().center(), pane, {pane->width() - 6, pane->height() / 2}));
        const auto& tree = ChatTabManager::instance()->tab(id)->splitTree;
        QTRY_COMPARE(tree.allLeaves().size(), 2);
        const auto* added = tree.node(tree.node(tree.rootId())->childB);
        QCOMPARE(added->view.channel.channelId, QString("stream"));
        QVERIFY(added->view.isVideo());
        QCOMPARE(clicked.count(), 0);
    }
    void playerOverlayShowsViewersAndTitle() {
        ChannelStore::instance()->addChannel({PlatformType::Kick, "target"}, "target", "target");
        ChannelStore::instance()->setLiveStatus({PlatformType::Kick, "target"}, true, 4069, "", "Morning news");
        auto* cell = player("target", {1100, 30})->cellAt(0, 0);
        QVERIFY(label(cell));
        QCOMPARE(cell->findChild<QLabel*>("playerViewers")->text(), QString("4.1K viewers"));
        QCOMPARE(cell->findChild<QLabel*>("playerStreamTitle")->text(), QString("Morning news"));
        ChannelStore::instance()->setLiveStatus({PlatformType::Kick, "target"}, false, 0);
        QVERIFY(cell->findChild<QLabel*>("playerViewers")->isHidden());
    }
    void bufferingIsOnlyShownWhenThePictureStops() {
        auto* cell = player("target", {1100, 30})->cellAt(0, 0);
        auto* loading = cell->findChild<QLabel*>("playerLoading");
        auto* stream = cell->findChild<StreamPlayer*>();
        QVERIFY(loading && stream);
        cell->findChild<KickVideoApi*>()->disconnect(cell);  // Its failed request would end the playback
        QVERIFY(!loading->isHidden());

        auto showPicture = [stream] { emit stream->positionChanged({0, 1}); };
        showPicture();
        QVERIFY(loading->isHidden());

        QTRY_VERIFY(!loading->isHidden());
        QCOMPARE(loading->text(), QString("Buffering..."));
        showPicture();
        QVERIFY(loading->isHidden());
    }
    void offlineIsShownWithoutTheControls() {
        auto* cell = player("target", {1100, 30})->cellAt(0, 0);
        auto* api = cell->findChild<KickVideoApi*>();
        auto* error = cell->findChild<QLabel*>("playerError");
        QVERIFY(error);
        cell->findChild<QWidget*>("controlsOverlay")->hide();
        emit api->errorOccurred("Stream is offline");
        QVERIFY(error->isVisible());
        QVERIFY(error->text().contains("Offline"));
        QVERIFY((error->geometry().center() - cell->rect().center()).manhattanLength() <= 2);
    }
    void reconnectingKeepsTheChosenQuality() {
        auto* cell = player("target", {1100, 30})->cellAt(0, 0);
        auto* api = cell->findChild<KickVideoApi*>();
        // What the menu says
        auto choose = [cell](const QString& name) {
            cell->findChild<QPushButton*>("playerSettings")->click();
            auto* menu = cell->findChild<QMenu*>("playerSettingsMenu");
            QString checked;
            for (auto* action : menu->findChild<QMenu*>("playerQualities")->actions()) {
                if (action->isChecked()) checked = action->text();
                if (action->text() == name) action->trigger();
            }
            delete menu;
            return checked;
        };
        auto stream = [](const QString& name) {
            StreamQuality q;
            q.quality = name;
            q.url = "http://127.0.0.1:9/" + name + ".m3u8";
            return q;
        };
        emit api->streamPlaylistReceived("target", {stream("1080p"), stream("480p")});
        QCOMPARE(choose("480p"), QString("1080p"));
        emit api->streamPlaylistReceived("target", {stream("1080p"), stream("720p"), stream("480p")});
        QCOMPARE(choose({}), QString("480p"));
        emit api->streamPlaylistReceived("target", {stream("1080p")});
        QCOMPARE(choose({}), QString("1080p"));
    }
    void paneHeaderDropKeepsBothSourcePanes() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, "bravo", 0}), "bravo",
                             manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        manager->setActiveTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto before = manager->tab(id)->splitTree.toJson();
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QVERIFY(pane);
        auto* header = pane->findChild<SplitPaneHeader*>();
        QVERIFY(header && header->isVisible());
        const auto sourceId = pane->view().channel.channelId;
        auto* target = player("target", {1100, 30});
        QVERIFY(QTest::qWaitForWindowExposed(target));
        auto* destination = target->cellAt(0, 0);
        QVERIFY(DesktopTestHarness::drag(header, {20, 14}, destination,
                                         {destination->width() - 40, destination->height() / 2}));
        QCOMPARE(target->columns(), 2);
        QCOMPARE(target->cellAt(0, 1)->channel().id(), sourceId);
        QCOMPARE(manager->tab(id)->splitTree.toJson(), before);
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 2);
    }
    void droppingIntoAnEmptyGridCellFillsOnlyThatCell() {
        auto* target = player("target", {1100, 30});
        target->expandRight(channel("right"), PlatformType::Kick);
        target->expandBottom(channel("bottom"), PlatformType::Kick);
        target->resize(440, 440);
        auto* source = player("source", {1100, 550});
        auto* handle = label(source->cellAt(0, 0));
        EmptyCellWidget* empty = nullptr;
        for (auto* cell : target->findChildren<EmptyCellWidget*>())
            if (cell->gridRow() == 1 && cell->gridCol() == 1) empty = cell;
        QVERIFY(empty && empty->isVisible());
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), empty, empty->rect().center()));
        QCOMPARE(target->rows(), 2);
        QCOMPARE(target->columns(), 2);
        QCOMPARE(target->cellAt(1, 1)->channel().id(), QString("source"));
        QCOMPARE(target->cellAt(0, 0)->channel().id(), QString("target"));
        QCOMPARE(source->cellAt(0, 0)->channel().id(), QString("source"));
    }
    void selfDropAndEscapeDoNotRemoveAPlayer() {
        auto* source = player("source", {1100, 30});
        auto* handle = label(source->cellAt(0, 0));
        QPointer<PlayerCellWidget> original(source->cellAt(0, 0));
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), original, original->rect().center()));
        QVERIFY(original);
        QCOMPARE(source->rows(), 1);
        QCOMPARE(source->columns(), 1);
        handle = label(original);
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), app->window(), {1200, 900}, true));
        QCOMPARE(source->cellAt(0, 0), original.data());
    }
    void invalidPayloadCannotMutateTheGrid() {
        auto* target = player("target", {1100, 30});
        auto* cell = target->cellAt(0, 0);
        QMimeData mime;
        mime.setText("unrelated");
        QDragEnterEvent enter({100, 100}, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(cell, &enter);
        QVERIFY(!enter.isAccepted());
        QCOMPARE(target->cellAt(0, 0), cell);
        QCOMPARE(target->columns(), 1);
    }
    void windowMenuHonorsCancelAndCopy_data() {
        QTest::addColumn<bool>("cancel");
        QTest::newRow("cancel") << true;
        QTest::newRow("add-right") << false;
    }
    void windowMenuHonorsCancelAndCopy() {
        QFETCH(bool, cancel);
        auto* target = player("target", {1100, 30});
        QPointer<PlayerCellWidget> original(target->cellAt(0, 0));
        QByteArray data;
        QDataStream stream(&data, QIODevice::WriteOnly);
        stream << static_cast<int>(PlatformType::Kick) << QString("source") << 0 << QString("source");
        QMimeData mime;
        mime.setData("application/x-streamchat-video", data);
        QDragEnterEvent enter({2, 150}, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &enter);
        QVERIFY(enter.isAccepted());
        bool menuSeen = false;
        QTimer::singleShot(50, target, [&]() {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu) return;
            menuSeen = true;
            if (cancel) QTest::keyClick(menu, Qt::Key_Escape);
            else {
                menu->setActiveAction(menu->actions().at(1));
                QTest::keyClick(menu, Qt::Key_Return);
            }
        });
        QDropEvent drop({2, 150}, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &drop);
        QVERIFY(menuSeen);
        QVERIFY(original);
        QCOMPARE(target->cellAt(0, 0), original.data());
        QCOMPARE(target->columns(), cancel ? 1 : 2);
        QCOMPARE(drop.isAccepted(), !cancel);
        if (!cancel) QCOMPARE(drop.dropAction(), Qt::CopyAction);
    }
};
QTEST_MAIN(TestDragDropPanes)
#include "test_drag_drop_panes.moc"
