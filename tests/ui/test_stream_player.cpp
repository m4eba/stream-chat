#include <QtTest>
#include <QHBoxLayout>
#include <QNetworkProxy>
#include "core/shared_network.h"
#include "helpers/http_test_server.h"
#include "player/hls_source.h"
#include "player/mpv_widget.h"
#include "player/stream_player.h"
#include "services/settings_manager.h"

// The fixtures are green0.ts to green3.ts, 1 second each with timestamps from 1001.4 s,
// and the fragmented MP4 blue0.m4s and blue1.m4s with the header blue.mp4
class TestStreamPlayer : public QObject {
    Q_OBJECT
    QTemporaryDir m_config;

    struct Server : HttpTestServer {
        Server() {
            for (const QString& name : QDir(STREAM_FIXTURES).entryList(QDir::Files)) {
                QFile file(STREAM_FIXTURES + name);
                if (file.open(QIODevice::ReadOnly)) files.insert("/" + name.toUtf8(), file.readAll());
            }
        }
        // Each entry is a segment, or a tag
        void setPlaylist(int sequence, const QByteArrayList& entries, double duration = 1) {
            QByteArray text = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:" + QByteArray::number(sequence) + "\n";
            for (const QByteArray& entry : entries) {
                if (!entry.startsWith('#')) text += "#EXTINF:" + QByteArray::number(duration) + ",live\n";
                text += entry + "\n";
            }
            files.insert("/live.m3u8", text);
        }
        QUrl playlist() const { return url().resolved(QUrl("live.m3u8")); }
        QByteArrayList requestedSegments() const {
            QByteArrayList segments;
            for (const QByteArray& path : requestedPaths)
                if (!path.endsWith(".m3u8")) segments.append(path.mid(1));
            return segments;
        }
    };
    static QColor colorOf(MpvWidget& widget) {
        const QImage picture = widget.grabFramebuffer();
        return picture.pixelColor(picture.rect().center());
    }
    static bool isGreen(const QColor& color) { return color.green() > 200 && color.red() < 60 && color.blue() < 60; }
    static bool isBlue(const QColor& color) { return color.blue() > 200 && color.red() < 60 && color.green() < 60; }

private slots:
    void initTestCase() {
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path());
        qputenv("XDG_CONFIG_HOME", m_config.path().toUtf8());
        sharedNetworkManager()->setProxy(QNetworkProxy::NoProxy);
        SettingsManager::instance()->setVideoBuffer(2);
    }
    void cleanupTestCase() { shutdownSharedNetwork(); }

    void itBeginsFarEnoughBehindForTheReserve_data() {
        QTest::addColumn<double>("duration");
        QTest::addColumn<double>("reserve");
        QTest::addColumn<QByteArrayList>("segments");
        QTest::newRow("short segments") << 1.0 << 1.0 << QByteArrayList{"green2.ts", "green3.ts"};
        QTest::newRow("long segments") << 4.0 << 1.0 << QByteArrayList{"green3.ts"};
        QTest::newRow("more than there is") << 1.0 << 20.0
                                            << QByteArrayList{"green0.ts", "green1.ts", "green2.ts", "green3.ts"};
    }
    void itBeginsFarEnoughBehindForTheReserve() {
        QFETCH(double, duration);
        QFETCH(double, reserve);
        QFETCH(QByteArrayList, segments);
        Server server;
        server.setPlaylist(7, {"green0.ts", "green1.ts", "green2.ts", "green3.ts"}, duration);
        HlsSource source;
        QSignalSpy arrived(&source, &HlsSource::segmentArrived);
        source.start(server.playlist(), reserve);
        QTRY_COMPARE(arrived.count(), segments.size());
        QTest::qWait(50);
        QCOMPARE(server.requestedSegments(), segments);
        QCOMPARE(arrived[0][1].toDouble(), duration);
    }
    void newSegmentsContinueTheirPart() {
        Server server;
        server.setPlaylist(7, {"green0.ts"});
        server.files.insert("/master.m3u8", "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\nlive.m3u8\n");
        HlsSource source;
        QSignalSpy arrived(&source, &HlsSource::segmentArrived);
        QSignalSpy ended(&source, &HlsSource::ended);
        source.start(server.url().resolved(QUrl("master.m3u8")), 1);
        QTRY_COMPARE(arrived.count(), 1);

        // An ad, and a segment that can't be downloaded
        server.setPlaylist(7, {"green0.ts", "green1.ts", "#EXT-X-DISCONTINUITY", "#EXT-X-MAP:URI=\"blue.mp4\"",
                               "blue0.m4s", "blue1.m4s", "missing.m4s", "blue1.m4s", "#EXT-X-ENDLIST"});
        QTRY_COMPARE(ended.count(), 1);
        QList<bool> beginsPart;
        for (const auto& segment : arrived) beginsPart.append(segment[2].toBool());
        QCOMPARE(beginsPart, QList<bool>({true, false, true, false, true}));
        const QByteArray header = server.files["/blue.mp4"];
        QCOMPARE(source.header(), header);
        QCOMPARE(arrived[1][0].toByteArray(), server.files["/green1.ts"]);
        QCOMPARE(arrived[2][0].toByteArray(), header + server.files["/blue0.m4s"]);
        QCOMPARE(arrived[3][0].toByteArray(), server.files["/blue1.m4s"]);
        QCOMPARE(arrived[4][0].toByteArray(), header + server.files["/blue1.m4s"]);
    }
    void segmentsKnowWhenTheyWereBroadcast() {
        Server server;
        server.setPlaylist(7, {"green0.ts", "#EXT-X-PROGRAM-DATE-TIME:2026-05-04T12:30:05.320Z", "green1.ts", "green2.ts",
                               "#EXT-X-PROGRAM-DATE-TIME:2026-05-04T14:31:00+02:00", "green3.ts", "#EXT-X-ENDLIST"});
        HlsSource source;
        QSignalSpy arrived(&source, &HlsSource::segmentArrived);
        source.start(server.playlist(), 20);
        QTRY_COMPARE(arrived.count(), 4);
        const QDateTime time(QDate(2026, 5, 4), QTime(12, 30, 5, 320), Qt::UTC);
        QVERIFY(!arrived[0][3].toDateTime().isValid());
        QCOMPARE(arrived[1][3].toDateTime(), time);
        QCOMPARE(arrived[2][3].toDateTime(), time.addSecs(1));  // Follows from the one before
        QCOMPARE(arrived[3][3].toDateTime(), QDateTime(QDate(2026, 5, 4), QTime(12, 31), Qt::UTC));
    }
    void itContinuesAtTheNewestSegmentAfterALongInterruption() {
        Server server;
        server.setPlaylist(7, {"green0.ts"});
        HlsSource source;
        QSignalSpy arrived(&source, &HlsSource::segmentArrived);
        source.start(server.playlist(), 0);
        QTRY_COMPARE(arrived.count(), 1);
        server.setPlaylist(20, {"green1.ts", "green2.ts", "green3.ts"});
        QTRY_COMPARE(arrived.count(), 2);
        QCOMPARE(server.requestedSegments(), QByteArrayList({"green0.ts", "green3.ts"}));
        QVERIFY(arrived[1][2].toBool());
    }

    void pictureAndSoundHaveTheSameTime() {
        Server server;
        server.setPlaylist(0, {"#EXT-X-PROGRAM-DATE-TIME:2026-05-04T12:30:05.320Z", "green0.ts", "green1.ts", "green2.ts",
                               "green3.ts", "#EXT-X-DISCONTINUITY",
                               "#EXT-X-MAP:URI=\"blue.mp4\"", "blue0.m4s", "blue1.m4s", "#EXT-X-ENDLIST"});
        SettingsManager::instance()->setVideoBuffer(20);
        MpvWidget video;
        video.resize(320, 180);
        video.show();
        StreamPlayer player(&video);
        player.setMuted(true);
        player.setSoundWanted(true);

        QList<PlayPosition> positions;
        QHash<int, PlayPosition> soundBegins;
        QHash<int, qint64> samples;
        QList<QPair<double, QDateTime>> soundTimes;
        connect(&player, &StreamPlayer::positionChanged, this, [&](const PlayPosition& p) { positions.append(p); });
        connect(&player, &StreamPlayer::soundDecoded, this, [&](const QByteArray& data, const PlayPosition& p,
                                                              const QDateTime& time) {
            if (p.part == 0) soundTimes.append({p.seconds, time});
            if (!soundBegins.contains(p.part)) soundBegins.insert(p.part, p);
            samples[p.part] += data.size() / 2;
        });
        QSignalSpy ended(&player, &StreamPlayer::ended);
        QSignalSpy failed(&player, &StreamPlayer::failed);
        player.play(server.playlist());
        QCOMPARE(player.state(), StreamPlayer::State::Playing);

        QTRY_VERIFY(isGreen(colorOf(video)));
        QTRY_VERIFY(!positions.isEmpty());
        QCOMPARE(positions[0].part, 0);
        QTRY_VERIFY_WITH_TIMEOUT(isBlue(colorOf(video)), 10000);
        QTRY_COMPARE(positions.last().part, 1);
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 10000);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(player.state(), StreamPlayer::State::Stopped);

        QVERIFY(qAbs(positions[0].seconds - 1001.4) < 0.3);
        QVERIFY(qAbs(soundBegins[0].seconds - 1001.4) < 0.1);
        QVERIFY(qAbs(soundBegins[1].seconds) < 0.1);
        QVERIFY(qAbs(samples[0] / 16000.0 - 4) < 0.1);
        QVERIFY(qAbs(samples[1] / 16000.0 - 2) < 0.1);

        const QDateTime broadcast(QDate(2026, 5, 4), QTime(12, 30, 5, 320), Qt::UTC);
        QCOMPARE(soundTimes.first().second, broadcast);
        const double elapsed = soundTimes.last().first - soundTimes.first().first;
        QVERIFY(elapsed > 3.5);
        QVERIFY(qAbs(broadcast.msecsTo(soundTimes.last().second) - 1000 * elapsed) <= 1);
    }
    void movingToAnotherWindowKeepsPlaying() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts"});
        SettingsManager::instance()->setVideoBuffer(20);
        QWidget first, second;
        for (auto* window : {&first, &second}) {
            window->resize(320, 180);
            (new QHBoxLayout(window))->setContentsMargins(0, 0, 0, 0);
            window->show();
        }
        auto* video = new MpvWidget();
        first.layout()->addWidget(video);
        StreamPlayer player(video);
        player.setMuted(true);
        player.play(server.playlist());
        QTRY_VERIFY(isGreen(colorOf(*video)));

        second.layout()->addWidget(video);
        QTRY_VERIFY(video->isVisible() && isGreen(colorOf(*video)));
        player.stop();
        delete video;
    }
    void aHiddenPlayerPlaysAndCanBeShownLater() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts"});
        SettingsManager::instance()->setVideoBuffer(20);
        MpvWidget video;
        StreamPlayer player(&video);
        player.setMuted(true);
        QSignalSpy positions(&player, &StreamPlayer::positionChanged);
        QSignalSpy failed(&player, &StreamPlayer::failed);
        player.play(server.playlist());
        QTRY_VERIFY(positions.count() > 5);
        video.show();
        QTRY_VERIFY(isGreen(colorOf(video)));
        QCOMPARE(failed.count(), 0);
    }
    void pauseStopsTheDownload() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts"});
        SettingsManager::instance()->setVideoBuffer(1);
        MpvWidget video;
        video.show();
        StreamPlayer player(&video);
        player.setMuted(true);
        QSignalSpy positions(&player, &StreamPlayer::positionChanged);
        player.play(server.playlist());
        QTRY_VERIFY(positions.count() > 0);
        player.pause();
        QCOMPARE(player.state(), StreamPlayer::State::Paused);
        const int requests = server.requestCount;
        positions.clear();
        QTest::qWait(1000);
        QCOMPARE(server.requestCount, requests);
        QCOMPARE(positions.count(), 0);
        player.play(server.playlist());
        QTRY_VERIFY(positions.count() > 0);
    }
    void aChangedBufferAppliesToRunningStreams() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts"});
        SettingsManager::instance()->setVideoBuffer(1);
        MpvWidget video;
        video.show();
        StreamPlayer player(&video);
        player.setMuted(true);
        player.play(server.playlist());
        QTRY_COMPARE(server.requestedSegments(), QByteArrayList({"green2.ts", "green3.ts"}));
        server.requestedPaths.clear();
        SettingsManager::instance()->setVideoBuffer(3);
        QTRY_COMPARE(server.requestedSegments(), QByteArrayList({"green0.ts", "green1.ts", "green2.ts", "green3.ts"}));
    }
    void aRecordingStartsWithTheSegmentAtTheTime() {
        Server server;
        server.setPlaylist(0, {"#EXT-X-PROGRAM-DATE-TIME:2026-05-01T10:00:00.500Z", "green0.ts", "green1.ts",
                               "green2.ts", "green3.ts", "#EXT-X-ENDLIST"});
        HlsSource source;
        QSignalSpy arrived(&source, &HlsSource::segmentArrived);
        QSignalSpy started(&source, &HlsSource::recordingStarted);
        QSignalSpy ended(&source, &HlsSource::ended);
        source.startAt(server.playlist(), 2.5);
        QTRY_COMPARE(ended.count(), 1);
        QCOMPARE(server.requestedSegments(), QByteArrayList({"green2.ts", "green3.ts"}));
        QCOMPARE(arrived[0][4].toDouble(), 2.0);
        QCOMPARE(started[0][0].toDateTime(), QDateTime::fromString("2026-05-01T10:00:00.500Z", Qt::ISODateWithMs));

        server.requestedPaths.clear();
        source.startAt(server.playlist(), 0);
        source.setHeld(true);
        QTest::qWait(300);
        QCOMPARE(server.requestedPaths, QByteArrayList({"/green0.ts"}));  // The playlist is known
        source.setHeld(false);
        QTRY_COMPARE(ended.count(), 2);
    }
    void aMissingRecordingFails() {
        Server server;
        server.setPlaylist(0, {"a.ts", "b.ts", "c.ts", "d.ts", "e.ts", "green0.ts", "#EXT-X-ENDLIST"});
        HlsSource source;
        QSignalSpy failed(&source, &HlsSource::failed);
        source.startAt(server.url().resolved(QUrl("other.m3u8")), 0);
        QTRY_COMPARE(failed.count(), 1);
        source.startAt(server.playlist(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 15000);
    }
    void aRecordingCanBeSeekedAndPaused() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts", "#EXT-X-DISCONTINUITY",
                               "#EXT-X-MAP:URI=\"blue.mp4\"", "blue0.m4s", "blue1.m4s", "#EXT-X-ENDLIST"});
        MpvWidget video;
        video.resize(320, 180);
        video.show();
        StreamPlayer player(&video);
        player.setMuted(true);
        player.setSoundWanted(true);
        QList<double> positions;
        QList<double> sounds;
        connect(&player, &StreamPlayer::recordingPositionChanged, this, [&](double time) { positions.append(time); });
        connect(&player, &StreamPlayer::soundDecoded, this,
                [&](const QByteArray&, const PlayPosition& position) { sounds.append(position.seconds); });
        QSignalSpy ended(&player, &StreamPlayer::ended);

        player.playRecording(server.playlist(), 2.5);
        QTRY_VERIFY(isGreen(colorOf(video)));
        QTRY_VERIFY(positions.size() > 3);
        for (double position : std::as_const(positions)) QVERIFY2(position > 2.4 && position < 4.5, qPrintable(QString::number(position)));
        QTRY_VERIFY(!sounds.isEmpty());
        QVERIFY(sounds[0] >= 1001.4 + 1.9 && sounds[0] < 1001.4 + 2.5);

        player.pause();
        QTest::qWait(300);
        positions.clear();
        QTest::qWait(500);
        QVERIFY(positions.isEmpty());
        player.seek(4.5);  // The other part
        QTRY_VERIFY(isBlue(colorOf(video)));
        QCOMPARE(player.state(), StreamPlayer::State::Paused);
        QVERIFY(qAbs(player.recordingPosition() - 4.5) < 0.1);
        player.resume();
        QTRY_VERIFY(player.recordingPosition() > 4.8);

        positions.clear();
        player.seek(0.5);
        QTRY_VERIFY(isGreen(colorOf(video)));
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 15000);
        QVERIFY(std::is_sorted(positions.cbegin(), positions.cend()));
        QVERIFY(positions.first() >= 0.45);
        QVERIFY(positions.last() > 5.5 && positions.last() < 6.1);
    }
    void aRecordingCanPlayFaster() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts", "green2.ts", "green3.ts", "#EXT-X-ENDLIST"});
        MpvWidget video;
        video.show();
        StreamPlayer player(&video);
        player.setMuted(true);
        QSignalSpy ended(&player, &StreamPlayer::ended);
        // Seconds it takes to get from 0.5 to 3.5
        const auto playingTime = [&] {
            ended.clear();
            player.playRecording(server.playlist(), 0);
            if (!QTest::qWaitFor([&] { return player.recordingPosition() > 0.5; }, 10000)) return 100.0;
            QElapsedTimer timer;
            timer.start();
            if (!QTest::qWaitFor([&] { return player.recordingPosition() > 3.5; }, 10000)) return 100.0;
            return timer.elapsed() / 1000.0;
        };
        player.setRecordingSpeed(4);  // Before it plays, and it stays
        const double fast = playingTime();
        QVERIFY2(fast < 1.5, qPrintable(QString::number(fast)));
        player.setRecordingSpeed(1);
        const double normal = playingTime();
        QVERIFY2(normal > 2.5 && normal < 4, qPrintable(QString::number(normal)));
    }
    void aRecordingIsNotDownloadedTooEarly() {
        Server server;
        QByteArrayList segments;
        for (int i = 0; i < 12; ++i) segments.append("green0.ts");
        server.setPlaylist(0, segments + QByteArrayList{"#EXT-X-ENDLIST"}, 10);
        MpvWidget video;
        StreamPlayer player(&video);
        player.setMuted(true);
        player.playRecording(server.playlist(), 0);
        QTRY_COMPARE(server.requestedSegments().size(), 4);
        player.pause();
        QTest::qWait(500);
        QCOMPARE(server.requestedSegments().size(), 4);
    }
    void closingWhileItPlaysIsSafe() {
        Server server;
        server.setPlaylist(0, {"green0.ts", "green1.ts"});  // Then mpv waits for more
        auto video = std::make_unique<MpvWidget>();
        video->show();
        auto player = std::make_unique<StreamPlayer>(video.get());
        player->setMuted(true);
        player->setSoundWanted(true);
        player->play(server.playlist());
        QTRY_VERIFY(isGreen(colorOf(*video)));
        player.reset();
        video.reset();
    }
    void timestampsMayWrapAround() {
        const PlayPosition before{0, 95443.0};
        QVERIFY(qAbs(before.until({0, 1.0}) - 1.718) < 0.001);
        QVERIFY(qAbs(PlayPosition{0, 1.0}.until(before) + 1.718) < 0.001);
    }
};

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);  // Like the app
    QApplication app(argc, argv);
    TestStreamPlayer test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_stream_player.moc"
