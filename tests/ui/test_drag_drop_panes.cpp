#include <QtTest>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMenu>
#include <QVideoSink>
#include <QTimer>
#include "helpers/desktop_test_harness.h"
#include "ui/player/stream_player_window.h"
#include "ui/player/player_cell_widget.h"
#include "ui/player/empty_cell_widget.h"
#include "ui/split/split_pane.h"
#include "ui/play_button.h"
#include "ui/channel_sidebar.h"
#include "services/channel_store.h"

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
        QCOMPARE(added->connectionKey.channelId, QString("stream"));
        QCOMPARE(added->contentType, PaneContentType::Video);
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
        auto* media = cell->findChild<QMediaPlayer*>();
        auto* sink = cell->findChild<QVideoSink*>();
        QVERIFY(loading && media && sink);
        cell->findChild<KickVideoApi*>()->disconnect(cell);  // Its failed request would end the playback
        emit media->mediaStatusChanged(QMediaPlayer::BufferingMedia);
        QVERIFY(!loading->isHidden());

        auto showPicture = [sink] {
            sink->setVideoFrame(QVideoFrame(QVideoFrameFormat({16, 16}, QVideoFrameFormat::Format_YUV420P)));
        };
        showPicture();
        QVERIFY(loading->isHidden());
        emit media->mediaStatusChanged(QMediaPlayer::BufferingMedia);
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
        auto* quality = cell->findChild<QComboBox*>();
        auto stream = [](const QString& name) {
            StreamQuality q;
            q.quality = name;
            q.url = "http://127.0.0.1:9/" + name + ".m3u8";
            return q;
        };
        emit api->streamPlaylistReceived("target", {stream("1080p"), stream("480p")});
        QCOMPARE(quality->currentIndex(), 0);
        quality->setCurrentIndex(1);
        emit api->streamPlaylistReceived("target", {stream("1080p"), stream("720p"), stream("480p")});
        QCOMPARE(quality->currentText(), QString("480p"));
        emit api->streamPlaylistReceived("target", {stream("1080p")});
        QCOMPARE(quality->currentText(), QString("1080p"));
    }
    void closingAPlayerWithAPictureIsSafe() {
        auto* window = player("target", {1100, 30});
        auto* cell = window->cellAt(0, 0);
        auto* sink = cell->findChild<QVideoSink*>();
        sink->setVideoFrame(QVideoFrame(QVideoFrameFormat({16, 16}, QVideoFrameFormat::Format_YUV420P)));
        // Qt clears the picture while it deletes the player, after the destructor of the cell
        bool cleared = false;
        connect(cell, &QObject::destroyed, sink, [&cleared, sink] {
            sink->setVideoFrame(QVideoFrame());
            cleared = true;
        });
        delete window;
        QVERIFY(cleared);
    }
    void paneHeaderDropKeepsBothSourcePanes() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, {PlatformType::Twitch, "bravo", 0}, "bravo",
                             manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        manager->setActiveTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto before = manager->tab(id)->splitTree.toJson();
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QVERIFY(pane);
        auto* header = pane->findChild<SplitPaneHeader*>();
        QVERIFY(header && header->isVisible());
        const auto sourceId = pane->connectionKey().channelId;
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
