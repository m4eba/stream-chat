#include <QtTest>
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QDoubleSpinBox>
#include <QRadioButton>
#include "helpers/desktop_test_harness.h"
#include "player/stream_player.h"
#include "providers/twitch/twitch_video_api.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/window_manager.h"
#include "ui/channel_sidebar.h"
#include "ui/chat_window.h"
#include "ui/player/player_cell_widget.h"
#include "ui/player/stream_player_window.h"
#include "ui/split/view_drag.h"
#include "ui/vod/vod_item.h"
#include "ui/vod/vod_thumbnail.h"
#include "ui/vod/vod_timeline.h"
#include "vod/chat_replay.h"
#include "vod/vod_session.h"
#include "vod/vod_views.h"

// The VODs are 6 seconds long, see test_stream_player.cpp
class TestVods : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static QJsonObject vod(int number)
    {
        return {{"id", QString::number(number)}, {"title", QString("VOD %1").arg(number)},
                {"recordedAt", "2026-05-01T10:00:00Z"}, {"lengthSeconds", 6}, {"status", "RECORDED"}, {"viewCount", 1500},
                {"previewThumbnailURL", "http://fixture.test/thumbnail.png"},
                {"seekPreviewsURL", "http://fixture.test/storyboard/info.json"},
                {"game", QJsonObject{{"displayName", "Chess"}}},
                {"owner", QJsonObject{{"id", "alpha"}, {"login", "alpha"}, {"displayName", "Alpha"}}}};
    }
    static QByteArray answer(const QByteArray& body)
    {
        const QJsonDocument request = QJsonDocument::fromJson(body);
        if (request.isArray()) {  // Older ones
            QJsonArray answers;
            for (const QJsonValue& query : request.array()) {
                QJsonObject found;
                static const QRegularExpression id("id:\"(\\d+)\"");
                for (const auto& match : id.globalMatch(query["query"].toString()))
                    found.insert("v" + match.captured(1), vod(match.captured(1).toInt()));
                answers.append(QJsonObject{{"data", found}});
            }
            return QJsonDocument(answers).toJson();
        }
        const QString query = request["query"].toString();
        if (query.contains("comments(")) {
            QJsonArray edges;
            for (int i = 0; i < 6; ++i) {
                edges.append(QJsonObject{{"node", QJsonObject{
                    {"id", QString("comment-%1").arg(i)},
                    {"createdAt", QString("2026-05-01T10:00:0%1.500Z").arg(i)},
                    {"commenter", QJsonObject{{"id", "5"}, {"login", "viewer"}, {"displayName", "Viewer"}}},
                    {"message", QJsonObject{{"userColor", "#ff0000"}, {"userBadges", QJsonArray()},
                        {"fragments", QJsonArray{QJsonObject{{"text", QString("message %1").arg(i)}}}}}}}}});
            }
            return QJsonDocument(QJsonObject{{"data", QJsonObject{{"video", QJsonObject{{"comments", QJsonObject{
                {"pageInfo", QJsonObject{{"hasNextPage", false}}}, {"edges", edges}}}}}}}}).toJson();
        }
        QJsonArray edges;
        for (int i = 0; i < 50; ++i) edges.append(QJsonObject{{"node", vod(1000 - i)}});
        return QJsonDocument(QJsonObject{{"data", QJsonObject{{"user", QJsonObject{{"id", "alpha"},
            {"videos", QJsonObject{{"totalCount", 70}, {"pageInfo", QJsonObject{{"hasNextPage", true}}},
                                   {"edges", edges}}}}}}}}).toJson();
    }
    static QByteArray png(const QSize& size, const QColor& left, const QColor& right)
    {
        QImage image(size, QImage::Format_RGB32);
        image.fill(left);
        for (int y = 0; y < size.height(); ++y)
            for (int x = size.width() / 2; x < size.width(); ++x) image.setPixelColor(x, y, right);
        QByteArray bytes;
        QBuffer buffer(&bytes);
        image.save(&buffer, "PNG");
        return bytes;
    }

    template <typename T>
    QList<T*> shown(const QString& name = {}) const
    {
        QList<T*> widgets = app->window()->findChildren<T*>(name);
        widgets.removeIf([](T* widget) { return !widget->isVisible(); });
        return widgets;
    }
    QPushButton* button(const QString& name) const { return shown<QPushButton>(name).value(0); }
    QString text(const QString& name) const
    {
        const auto* label = shown<QLabel>(name).value(0);
        return label ? label->text() : QString();
    }
    void openBrowser()
    {
        ChannelStore::instance()->addChannel({PlatformType::Twitch, "alpha"}, "alpha", "Alpha", {});
        emit app->window()->findChild<ChannelSidebar*>()->openVodsRequested({PlatformType::Twitch, "alpha"});
        QTRY_COMPARE(shown<VodItem>().size(), 20);
    }
    // Returns its cell, playing
    PlayerCellWidget* play(const QString& id, double seconds)
    {
        auto* manager = StreamPlayerManager::instance();
        emit shown<VodItem>().value(0)->playRequested(TwitchVods(id), seconds);
        auto* cell = manager->windows().isEmpty() ? nullptr : manager->windows().last()->cellAt(0, 0);
        if (cell) sendPlaylist(cell, id);
        return cell;
    }
    static Vod TwitchVods(const QString& id)
    {
        Vod vod;
        vod.platform = PlatformType::Twitch;
        vod.id = id;
        vod.channelId = vod.channelName = vod.displayName = "alpha";
        vod.title = "VOD " + id;
        vod.start = QDateTime::fromString("2026-05-01T10:00:00Z", Qt::ISODate);
        vod.duration = 6;
        return vod;
    }
    static void sendPlaylist(PlayerCellWidget* cell, const QString& id)
    {
        auto* error = cell->findChild<QLabel*>("playerError");
        QTRY_VERIFY(!error->isHidden());  // The real address is blocked
        cell->setMuted(true);
        StreamQuality quality;
        quality.quality = "160p";
        quality.url = "http://fixture.test/vod.m3u8";
        emit cell->findChild<TwitchVideoApi*>()->vodPlaylistReceived(id, {quality});
        QTRY_VERIFY(cell->findChild<StreamPlayer*>()->recordingPosition() > 0.1);
    }
    static ViewKey playerView(const QString& id) { return VodViews::player(PlatformType::Twitch, "alpha", id); }
    static ViewKey chatView(const QString& id) { return VodViews::chat(PlatformType::Twitch, "alpha", id); }
    static std::shared_ptr<ChatReplay> replay(const QString& id)
    {
        return ChatReplay::find(chatView(id));
    }

private slots:
    void initTestCase()
    {
        app = std::make_unique<DesktopTestHarness>();
        app->twitchGql = &TestVods::answer;
        app->files["/thumbnail.png"] = png({320, 180}, Qt::gray, Qt::gray);
        app->files["/storyboard/sheet.png"] = png({160, 45}, Qt::green, Qt::blue);
        app->files["/storyboard/info.json"] = R"([{"count":2,"width":80,"rows":1,"images":["sheet.png"],
            "interval":3,"quality":"high","cols":2,"height":45}])";
        for (const QString& name : QDir(STREAM_FIXTURES).entryList(QDir::Files)) {
            QFile file(STREAM_FIXTURES + name);
            if (file.open(QIODevice::ReadOnly)) app->files.insert("/" + name, file.readAll());
        }
        app->files["/vod.m3u8"] = "#EXTM3U\n#EXTINF:1,\ngreen0.ts\n#EXTINF:1,\ngreen1.ts\n#EXTINF:1,\ngreen2.ts\n"
                                  "#EXTINF:1,\ngreen3.ts\n#EXT-X-DISCONTINUITY\n#EXT-X-MAP:URI=\"blue.mp4\"\n"
                                  "#EXTINF:1,\nblue0.m4s\n#EXTINF:1,\nblue1.m4s\n#EXT-X-ENDLIST\n";
        QJsonArray older;
        for (int i = 50; i < 70; ++i) older.append(QJsonObject{{"id", QString::number(1000 - i)}});
        app->files["/twitch/videos"] = QJsonDocument(QJsonObject{
            {"data", older}, {"pagination", QJsonObject{{"cursor", "more"}}}}).toJson();
    }
    void cleanup()
    {
        app->clear();
        SettingsManager::instance()->setShowsVodGrid(true);
        SettingsManager::instance()->setReplaySource(ReplaySource::Platform);
        SettingsManager::instance()->setReplayOffset(PlatformType::Twitch, "alpha", 0);
    }

    void theBrowserShowsAllVodsInPages()
    {
        openBrowser();
        QCOMPARE(text("vodRange"), QString::fromUtf8("1–20 of 70"));
        QCOMPARE(text("vodTitle"), "VOD 1000");
        QVERIFY(text("vodDetails").contains("Chess") && text("vodDetails").contains("1.5K views"));
        QVERIFY(!button("vodPreviousPage")->isEnabled());
        QTest::mouseClick(button("vodNextPage"), Qt::LeftButton);
        QCOMPARE(text("vodRange"), QString::fromUtf8("21–40 of 70"));
        QTest::mouseClick(button("vodNextPage"), Qt::LeftButton);
        QTRY_COMPARE(text("vodRange"), QString::fromUtf8("41–60 of 70"));
        QTRY_COMPARE(shown<VodItem>().size(), 20);
        QCOMPARE(shown<QLabel>("vodTitle").last()->text(), "VOD 941");
        QTest::mouseClick(button("vodPreviousPage"), Qt::LeftButton);
        QCOMPARE(text("vodTitle"), "VOD 980");

        // It is the same after looking at another tab
        const int tab = ChatTabManager::instance()->activeTabId();
        app->open("bravo");
        QTRY_VERIFY(shown<VodItem>().isEmpty());
        ChatTabManager::instance()->setActiveTab(tab);
        QTRY_COMPARE(text("vodRange"), QString::fromUtf8("21–40 of 70"));
        QTest::mouseClick(button("vodRefresh"), Qt::LeftButton);
        QTRY_COMPARE(text("vodRange"), QString::fromUtf8("1–20 of 70"));

        // The sidebar opens it only once
        const int tabs = ChatTabManager::instance()->tabOrder().size();
        emit app->window()->findChild<ChannelSidebar*>()->openVodsRequested({PlatformType::Twitch, "alpha"});
        QCOMPARE(ChatTabManager::instance()->tabOrder().size(), tabs);
    }
    void rowsHaveATimeline()
    {
        openBrowser();
        QVERIFY(shown<VodTimeline>().isEmpty());
        QTest::mouseClick(button("vodRows"), Qt::LeftButton);
        QVERIFY(!SettingsManager::instance()->showsVodGrid());
        QTRY_VERIFY(!shown<VodTimeline>().isEmpty());
        auto* timeline = shown<VodTimeline>().first();

        auto* preview = timeline->findChild<QWidget*>("vodTimelinePreview");
        // Until the rows have their place, they can move away from below the pointer
        const auto colorAt = [&](double share) {
            QTest::mouseMove(timeline, {int(timeline->width() * share), 10});
            return preview->isVisible() ? preview->grab().toImage().pixelColor(preview->width() / 2, 40) : QColor();
        };
        QTRY_COMPARE(colorAt(0.25), QColor(Qt::green));
        QTRY_COMPARE(colorAt(0.75), QColor(Qt::blue));
    }
    void hoveringAPictureGoesThroughTheVod()
    {
        openBrowser();
        auto* thumbnail = shown<VodThumbnail>().first();
        const auto color = [&] { return thumbnail->grab().toImage().pixelColor(120, 60); };
        QTRY_COMPARE(color(), QColor(Qt::gray));
        QTest::mouseMove(thumbnail, {30, 50});
        QTest::mouseMove(thumbnail, {40, 50});
        QTRY_COMPARE(color(), QColor(Qt::green));
        QTest::mouseMove(thumbnail, {200, 50});
        QTRY_COMPARE(color(), QColor(Qt::blue));
        QSignalSpy clicked(thumbnail, &VodThumbnail::clicked);
        QTest::mouseClick(thumbnail, Qt::LeftButton, {}, {180, 50});
        QCOMPARE(clicked.count(), 1);
        QVERIFY(qAbs(clicked[0][0].toDouble() - 6 * 180.0 / 239) < 0.1);
        app->clear();
    }
    void theChatFollowsThePlayer()
    {
        openBrowser();
        auto* cell = play("77", 2);
        QVERIFY(cell);
        auto* player = cell->findChild<StreamPlayer*>();
        QTRY_VERIFY(player->recordingPosition() > 2.1);

        // The chat is open next to the list of VODs
        QCOMPARE(ChatTabManager::instance()->tabOrder().size(), 2);
        const auto chat = replay("77");
        QVERIFY(chat);
        QVERIFY(button("replaySettings"));
        QTRY_VERIFY(chat->messages().size() >= 2);
        QCOMPARE(chat->messages()[0].rawContent(), "message 0");
        QVERIFY(shown<QLabel>("chatStatus").isEmpty());

        cell->findChild<QPushButton*>("playPauseButton")->click();
        QCOMPARE(player->state(), StreamPlayer::State::Paused);
        QCOMPARE(chat->session()->state(), VodSession::State::Paused);
        const auto paused = chat->messages().size();
        QTest::qWait(1200);
        QCOMPARE(chat->messages().size(), paused);

        emit cell->findChild<VodTimeline*>()->clicked(0.2);
        QTRY_COMPARE(chat->messages().size(), 0);
        QCOMPARE(player->state(), StreamPlayer::State::Paused);
        cell->findChild<QPushButton*>("playPauseButton")->click();
        QTRY_COMPARE(chat->messages().size(), 1);

        // Another time of the same VOD needs no second player or chat
        openBrowser();
        emit shown<VodItem>().first()->playRequested(TwitchVods("77"), 4.8);
        QCOMPARE(StreamPlayerManager::instance()->windows().size(), 1);
        QCOMPARE(ChatTabManager::instance()->tabOrder().size(), 2);
        QTRY_VERIFY(chat->messages().size() >= 4);

        StreamPlayerManager::instance()->closeAllWindows();
        QTRY_COMPARE(text("chatStatus").left(12), "Disconnected");
        QVERIFY(chat->messages().size() >= 4);
        QCOMPARE(replay("77"), chat);
    }
    void aFinishedVodStartsAgainWithItsChat()
    {
        openBrowser();
        auto* cell = play("80", 4.5);
        QVERIFY(cell);
        auto* player = cell->findChild<StreamPlayer*>();
        const auto chat = replay("80");
        QTRY_COMPARE_WITH_TIMEOUT(player->state(), StreamPlayer::State::Stopped, 15000);
        QVERIFY(chat->messages().size() >= 5);

        cell->findChild<QPushButton*>("playPauseButton")->click();
        QTRY_VERIFY(chat->messages().size() <= 1);
        QTRY_VERIFY(player->recordingPosition() > 0.1 && player->recordingPosition() < 3);
        QTRY_VERIFY(chat->messages().size() >= 2);
    }
    void anInterruptionIsNotShownAsAnError()
    {
        openBrowser();
        auto* cell = play("81", 0);
        QVERIFY(cell);
        emit cell->findChild<TwitchVideoApi*>()->errorOccurred("Connection lost");
        QVERIFY(cell->findChild<QLabel*>("playerError")->isHidden());
        QCOMPARE(cell->findChild<StreamPlayer*>()->state(), StreamPlayer::State::Playing);
    }
    void vodTabsAreClosedInsteadOfHidden()
    {
        openBrowser();
        auto* manager = ChatTabManager::instance();
        // Closing hides other tabs, but the sidebar couldn't bring this one back
        const int list = manager->activeTabId();
        emit app->tabs()->tabCloseRequested(list);
        QVERIFY(!manager->tab(list));

        openBrowser();
        emit app->window()->findChild<ChannelSidebar*>()->removeChannelRequested({PlatformType::Twitch, "alpha"});
        QCOMPARE(manager->tabCount(), 0);
    }
    void theReplayHasSettings()
    {
        openBrowser();
        QVERIFY(play("78", 0));
        QTRY_VERIFY(button("replaySettings"));
        QTest::mouseClick(button("replaySettings"), Qt::LeftButton);
        auto* popup = app->window()->findChild<QWidget*>("replaySettingsPopup");
        QVERIFY(popup && popup->isVisible());
        QVERIFY(popup->findChild<QRadioButton*>("replayFromPlatform")->isChecked());
        popup->findChild<QDoubleSpinBox*>("replayOffset")->setValue(1.5);
        QCOMPARE(replay("78")->offset(), 1.5);
        popup->findChild<QRadioButton*>("replayFromLogs")->click();
        QCOMPARE(replay("78")->source(), ReplaySource::LocalLogs);
        QTRY_VERIFY(text("chatStatus").contains("no local log"));
        popup->close();
    }
    void aMovedPlayerContinues()
    {
        openBrowser();
        auto* cell = play("79", 1);
        QVERIFY(cell);
        QTRY_VERIFY(cell->findChild<StreamPlayer*>()->recordingPosition() > 1.5);
        cell->findChild<QPushButton*>("playPauseButton")->click();

        // Like dropping it on a pane of the chat
        auto* manager = ChatTabManager::instance();
        const int tab = manager->findVisibleTabs(chatView("79")).value(0);
        SplitTree tree = manager->tab(tab)->splitTree;
        tree.setRootId(tree.createBranch(SplitDirection::Horizontal, tree.rootId(),
                                         tree.createLeaf(playerView("79"))));
        manager->setSplitTree(tab, tree);
        emit cell->draggedOut();
        QTRY_VERIFY(StreamPlayerManager::instance()->windows().isEmpty());
        QTRY_COMPARE(shown<PlayerCellWidget>().size(), 1);
        auto* moved = shown<PlayerCellWidget>().first();
        sendPlaylist(moved, "79");
        auto* player = moved->findChild<StreamPlayer*>();
        QCOMPARE(player->state(), StreamPlayer::State::Paused);
        QVERIFY(player->recordingPosition() >= 1.5);
        QVERIFY(replay("79")->status().isEmpty());

        // It also continues after looking at another tab
        const double position = player->recordingPosition();
        app->open("bravo");
        QTRY_VERIFY(shown<PlayerCellWidget>().isEmpty());
        manager->setActiveTab(tab);
        QTRY_COMPARE(shown<PlayerCellWidget>().size(), 1);
        QVERIFY(VodSession::get(PlatformType::Twitch, "79")->position() >= position);

        // And in a window of its own again
        auto* docked = shown<PlayerCellWidget>().first();
        sendPlaylist(docked, "79");
        auto* stream = docked->findChild<StreamPlayer*>();
        const double dockedPosition = stream->recordingPosition();
        const auto state = stream->state();
        button("panePopOut")->click();
        QTRY_VERIFY(shown<PlayerCellWidget>().isEmpty());
        QCOMPARE(StreamPlayerManager::instance()->windows().size(), 1);
        QCOMPARE(StreamPlayerManager::instance()->windows().first()->cellAt(0, 0), docked);
        QCOMPARE(stream->state(), state);  // The same player, so it didn't load again
        QVERIFY(stream->recordingPosition() >= dockedPosition);
        QCOMPARE(manager->tab(tab)->splitTree.allLeaves().size(), 1);
    }
    void theSpeedStaysWithTheVod()
    {
        openBrowser();
        auto* cell = play("1", 0);
        cell->findChild<QPushButton*>("playerSettings")->click();
        auto* speeds = cell->findChild<QMenu*>("playerSpeeds");
        QVERIFY(speeds);
        QCOMPARE(speeds->title(), QString("Speed: 1\u00d7"));
        QCOMPARE(speeds->actions().last()->text(), QString("4\u00d7"));
        speeds->actions().last()->trigger();
        cell->findChild<QMenu*>("playerSettingsMenu")->close();
        QCOMPARE(VodSession::get(PlatformType::Twitch, "1")->speed(), 4.0);

        // Another player of it, e.g. after it was dragged into a tab
        PlayerCellWidget moved({Channel("alpha", "alpha", "alpha", PlatformType::Twitch), "1"}, PlatformType::Twitch, nullptr);
        moved.findChild<QPushButton*>("playerSettings")->click();
        QCOMPARE(moved.findChild<QMenu*>("playerSpeeds")->title(), QString("Speed: 4\u00d7"));

        PlayerCellWidget live(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        live.findChild<QPushButton*>("playerSettings")->click();
        QVERIFY(live.findChild<QMenu*>("playerSettingsMenu") && !live.findChild<QMenu*>("playerSpeeds"));
    }
    void vodsStayVodsWhenTheyAreDropped_data()
    {
        QTest::addColumn<ViewKey>("view");
        QTest::addColumn<QString>("vodId");
        const ConnectionKey alpha{PlatformType::Twitch, "alpha", 0};
        QTest::newRow("player") << playerView("82") << "82";
        QTest::newRow("chat replay") << chatView("82") << "82";
        QTest::newRow("list") << VodViews::list(PlatformType::Twitch, "alpha") << "";
        QTest::newRow("stream") << ViewKey::video(alpha) << "";
    }
    void vodsStayVodsWhenTheyAreDropped()
    {
        QFETCH(ViewKey, view);
        QFETCH(QString, vodId);
        const Channel alpha("alpha", "alpha", "Alpha", PlatformType::Twitch);
        QMimeData fromPlayer, fromPane, fromTab;
        ViewDrag::write(&fromPlayer, {view, "alpha"});
        ViewDrag::write(&fromPane, {view, "alpha", QUuid::createUuid()});
        ViewDrag::writeTab(&fromTab, 999999, view, alpha);
        for (const QMimeData* mime : {&fromPlayer, &fromPane, &fromTab}) {
            QCOMPARE(ViewDrag::read(mime)->view, view);
            const auto video = PlayedVideo::fromDrag(mime);
            QVERIFY(video);
            QCOMPARE(video->channel.id(), "alpha");
            QCOMPARE(video->vodId, vodId);
        }
    }
    void aReplayIsOpenInOnlyOneWindow()
    {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(chatView("83"), "alpha");
        const auto inWindow = replay("83");
        QVERIFY(inWindow);
        openBrowser();
        const int tabs = ChatTabManager::instance()->tabCount();
        QVERIFY(play("83", 1));
        QCOMPARE(ChatTabManager::instance()->tabCount(), tabs);
        QTRY_VERIFY(!inWindow->messages().isEmpty());
        window->close();
    }
    void theReplayOpensItsPlayerAgain()
    {
        ChatTabManager::instance()->openView(chatView("84"), "alpha");
        QTRY_VERIFY(button("replayPlay"));
        // Title and play on the left, the rest next to the close button
        const auto x = [&](const QString& name) { return button(name)->x(); };
        QVERIFY(x("replayPlay") < x("paneTranslate") - 100);
        QVERIFY(x("paneTranslate") < x("replaySettings") && x("replaySettings") < x("paneClose"));
        QVERIFY(x("paneClose") - x("paneTranslate") < 100);
        button("replayPlay")->click();
        const auto windows = StreamPlayerManager::instance()->windows();
        QCOMPARE(windows.size(), 1);
        QCOMPARE(VodSession::get(PlatformType::Twitch, "84")->player(), windows[0]->cellAt(0, 0));
    }
    void layoutsOfTestBuildsAreStillRead()
    {
        const auto leaf = [](const QString& contentType, const QString& view) {
            return QJsonObject{{"type", "leaf"}, {"platform", 0}, {"channelId", "alpha"}, {"accountId", 0},
                               {"contentType", contentType}, {"view", view}};
        };
        QCOMPARE(*ViewKey::fromJson(leaf("chat", "vods")), VodViews::list(PlatformType::Twitch, "alpha"));
        QCOMPARE(*ViewKey::fromJson(leaf("video", "vod/85")), playerView("85"));
        QCOMPARE(*ViewKey::fromJson(leaf("chat", "vod/85")), chatView("85"));
    }
    void vodViewsComeBackAfterARestart()
    {
        QTemporaryDir root;
        const auto written = DesktopTestHarness::persistedSession(root.path(), "seed-vods");
        QCOMPARE(written["tabs"].toArray().size(), 1);
        QVERIFY(written["tabs"][0]["name"].toString().startsWith("alpha VODs, alpha VOD"));
        const auto restored = DesktopTestHarness::persistedSession(root.path(), "inspect");
        QCOMPARE(restored["tabs"], written["tabs"]);
        const auto views = SplitTree::fromJson(restored["tabs"][0]["tree"].toObject()).views();
        QCOMPARE(QSet<ViewKey>(views.begin(), views.end()),
                 (QSet<ViewKey>{VodViews::list(PlatformType::Twitch, "alpha"), chatView("77"), playerView("77")}));
    }
    void aReplayKeepsItsEmotes()
    {
        const auto isLoaded = [] { return EmoteCache::instance()->findEmote("Wave", "alpha").isValid(); };
        auto* manager = ChatTabManager::instance();
        const int chat = app->open("alpha");
        const int replay = manager->openView(chatView("86"), "alpha");
        emit EmoteCache::instance()->findChild<SevenTVProvider*>()->emoteAdded(
            "alpha", Emote("wave", "Wave", EmoteProvider::SevenTV, QUrl()));
        QVERIFY(isLoaded());
        manager->closeTab(chat);
        QVERIFY(isLoaded());
        manager->closeTab(replay);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!isLoaded());
    }
};

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    TestVods test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_vods.moc"
