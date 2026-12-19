#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include "helpers/desktop_test_harness.h"
#include "helpers/fake_claude.h"
#include "services/chat_history.h"
#include "vod/chat_replay.h"
#include "vod/kick_replay.h"
#include "vod/kick_vods.h"
#include "vod/log_replay.h"
#include "vod/twitch_vods.h"
#include "vod/vod_views.h"

namespace {

const QDateTime START = QDateTime::fromString("2026-05-01T10:00:00Z", Qt::ISODate);

ChatMessage messageAt(double seconds, const QString& text = "Hola")
{
    ChatMessage message(QString("id-%1").arg(seconds), "1", ChatUser(), text, PlatformType::Twitch);
    message.setTimestamp(START.addMSecs(qint64(seconds * 1000)));
    return message;
}

// One message per second, in pages of 10 seconds
class FakeSource : public ChatReplaySource {
public:
    struct Log {
        QList<int> loads;  // Seconds
        ReplaySource kind = ReplaySource::Platform;
        QString error;
    };
    explicit FakeSource(std::shared_ptr<Log> log) : m_log(std::move(log)) {}
    void load(qint64 from, bool withEarlier, const Handler& handler) override
    {
        const int seconds = int((from - START.toMSecsSinceEpoch()) / 1000);
        m_log->loads.append(seconds);
        ReplayPage page;
        page.error = m_log->error;
        for (int i = qMax(0, seconds - (withEarlier ? 5 : 0)); i < seconds + 10 && page.error.isEmpty(); ++i)
            page.messages.append(messageAt(i));
        page.next = from + 10000;
        QTimer::singleShot(0, this, [=] { handler(page); });
    }

private:
    std::shared_ptr<Log> m_log;
};

class CountingSource : public ChatReplaySource {
public:
    void load(qint64, bool, const Handler&) override {}
    using ChatReplaySource::readError;
};

}  // namespace

class TestVodData : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    QObject player;
    std::shared_ptr<FakeSource::Log> log;
    int vodCount = 0;

    std::unique_ptr<ChatReplay> replayOf(const QString& id)
    {
        log = std::make_shared<FakeSource::Log>();
        auto replay = std::make_unique<ChatReplay>(
            VodViews::chat(PlatformType::Twitch, "1", id), [this](ReplaySource kind, const Vod&) {
            log->kind = kind;
            return std::make_unique<FakeSource>(log);
        });
        Vod vod;
        vod.platform = PlatformType::Twitch;
        vod.id = id;
        vod.start = START;
        vod.title = "Title";
        vod.duration = 3600;
        replay->session()->setVod(vod);
        replay->session()->attach(&player);
        replay->start("alpha");
        return replay;
    }
    void playAt(const ChatReplay& replay, double seconds, VodSession::State state = VodSession::State::Playing)
    {
        replay.session()->report(&player, state, seconds);
    }
    static double lastTime(const ChatReplay& replay)
    {
        return replay.messages().isEmpty() ? -1 : START.msecsTo(replay.messages().last().timestamp()) / 1000.0;
    }

private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup()
    {
        auto* settings = SettingsManager::instance();
        settings->setTranslatesChat(PlatformType::Twitch, "alpha", false);
        settings->setReplaySource(ReplaySource::Platform);
        settings->setReplayOffset(PlatformType::Twitch, "alpha", 0);
    }

    void twitchVodsAreRead()
    {
        const Vod vod = TwitchVods::parse(QJsonDocument::fromJson(R"({"id":"2900000001","title":"A title",
            "recordedAt":"2026-05-01T10:00:00Z","lengthSeconds":7200,"status":"RECORDED","viewCount":1234,
            "previewThumbnailURL":"https:\/\/example.com/a.jpg","seekPreviewsURL":"https:\/\/example.com/x/info.json",
            "game":{"displayName":"Just Chatting"},"owner":{"id":"12","login":"alpha","displayName":"Alpha"}})").object());
        QCOMPARE(vod.id, "2900000001");
        QCOMPARE(vod.start, START);
        QCOMPARE(vod.duration, 7200.0);
        QCOMPARE(vod.views, 1234);
        QCOMPARE(vod.category, "Just Chatting");
        QCOMPARE(vod.channelName, "alpha");
        QCOMPARE(vod.displayName, "Alpha");
        QVERIFY(!vod.isRunning);
        QVERIFY(!TwitchVods::parse({}).isValid());
    }
    void kickVodsAreRead()
    {
        const Vod vod = KickVods::parse(QJsonDocument::fromJson(R"({"id":"01a2","title":"London",
            "start_time":"2026-05-01T10:00:00Z","duration":18528,"is_live":false,"viewer_count":9,
            "recording_url":"https:\/\/stream.example.com/a/media/hls/master.m3u8","thumbnail":{"src":"https:\/\/example.com/t"},
            "category":{"name":"IRL"},"channel":{"id":301,"slug":"alpha","username":"Alpha"}})").object());
        QCOMPARE(vod.channelId, "301");
        QCOMPARE(vod.start, START);
        const Storyboard storyboard = KickVods::storyboard(vod);
        QVERIFY(storyboard.isValid());
        QCOMPARE(storyboard.count, 308);
        QCOMPARE(storyboard.sheets.size(), 2);
        QCOMPARE(storyboard.sheets[1], QUrl("https://stream.example.com/a/media/thumbnails/thumbnail-sheet-1.webp"));
        QCOMPARE(storyboard.tileRect(storyboard.indexAt(61 * 6)), QRect(180, 101, 180, 101));
        QCOMPARE(storyboard.sheetOf(storyboard.indexAt(250 * 60)), 1);
        QCOMPARE(storyboard.indexAt(1e9), 307);

        const Storyboard pictures = KickVods::singlePictures(storyboard);
        QVERIFY(pictures.isValid() && pictures.hasSinglePictures());
        QCOMPARE(pictures.sheets.value(pictures.sheetOf(pictures.indexAt(61 * 6))),
                 QUrl("https://stream.example.com/a/media/thumbnails/thumb6.jpg"));
        QCOMPARE(pictures.tileRect(6), QRect(0, 0, 320, 180));
    }
    void runningKickVodsHaveALength()
    {
        QJsonObject video{{"id", "01a3"}, {"is_live", true}, {"duration", 0},
                          {"start_time", QDateTime::currentDateTimeUtc().addSecs(-600).toString(Qt::ISODate)},
                          {"recording_url", "https://stream.example.com/a/media/hls/master.m3u8"}};
        const Vod vod = KickVods::parse(video);
        QVERIFY(vod.duration >= 599 && vod.duration < 660);
        QVERIFY(KickVods::storyboard(vod).hasSinglePictures());
    }
    void changedAnswersAreNotTakenForEmptyOnes()
    {
        const auto error = [](const char* json) { return KickVods::parseList(QJsonDocument::fromJson(json)).error; };
        QCOMPARE(error("<html>"), "Can't reach Kick");
        QCOMPARE(error(R"({"data":[]})"), "");
        QCOMPARE(error(R"({"data":[{"id":"1","start_time":"2026-05-01T10:00:00Z"},{"uuid":"2"}]})"), "");
        for (const char* changed : {R"({"videos":[]})", R"({"data":[{"uuid":"1"}]})", R"({"data":[{"id":"1","began":"?"}]})"})
            QVERIFY(error(changed).contains("Kick changed"));

        CountingSource changed;
        QCOMPARE(changed.readError(PlatformType::Twitch, 0, 0), "");
        QCOMPARE(changed.readError(PlatformType::Twitch, 3, 0), "");  // Maybe only odd ones
        QVERIFY(changed.readError(PlatformType::Twitch, 20, 0).contains("Twitch changed"));
        CountingSource usual;
        QCOMPARE(usual.readError(PlatformType::Kick, 20, 1), "");
        QCOMPARE(usual.readError(PlatformType::Kick, 20, 0), "");
    }
    void theLargestStoryboardOfTwitchIsUsed()
    {
        const Storyboard storyboard = TwitchVods::parseStoryboard(R"([
            {"count":100,"width":110,"rows":10,"images":["a-low-0.jpg"],"interval":60,"quality":"low","cols":10,"height":62},
            {"count":100,"width":220,"rows":5,"images":["a-high-0.jpg","a-high-1.jpg","a-high-2.jpg","a-high-3.jpg"],
             "interval":60,"quality":"high","cols":5,"height":124}])", QUrl("https://example.com/b/info.json"));
        QCOMPARE(storyboard.tile, QSize(220, 124));
        QCOMPARE(storyboard.sheets[3], QUrl("https://example.com/b/a-high-3.jpg"));
        QVERIFY(!TwitchVods::parseStoryboard("nothing", {}).isValid());
    }
    void kickContinuesWhereItsAnswerWasCut()
    {
        const qint64 from = START.toMSecsSinceEpoch();
        QCOMPARE(KickReplay::nextTime(from, {messageAt(1)}), from + 5000);
        QList<ChatMessage> many;
        for (int i = 0; i < 20; ++i) many.append(messageAt(i * 0.1));
        QCOMPARE(KickReplay::nextTime(from, many), from + 1000);

        ReplayPage page;
        KickReplay::setNext(page, from, from + 60000);
        QVERIFY(!page.isEnd);
        QCOMPARE(page.next, from + 5000);
        KickReplay::setNext(page, from, from + 2000);  // More can be written in the rest of the time
        QVERIFY(page.isEnd);
        QCOMPARE(page.next, from + 2000);
    }

    void messagesFollowThePlayer()
    {
        const auto replay = replayOf("follow");
        QVERIFY(replay->status().contains("Disconnected"));
        QVERIFY(log->loads.isEmpty());
        playAt(*replay, 100);
        QVERIFY(replay->status().isEmpty());
        QTRY_COMPARE(lastTime(*replay), 100.0);
        QCOMPARE(replay->messages().size(), 6);  // Some from before
        QTRY_COMPARE(log->loads, QList<int>({100, 110}));  // And 20 seconds ahead

        QSignalSpy added(replay.get(), &ChatReplay::messageAdded);
        playAt(*replay, 103.5);
        QCOMPARE(added.count(), 3);
        QTest::qWait(50);
        const int loads = log->loads.size();
        playAt(*replay, 103.5, VodSession::State::Paused);
        QTest::qWait(50);
        QCOMPARE(added.count(), 3);
        QCOMPARE(log->loads.size(), loads);
    }
    void seekingMovesTheChat()
    {
        const auto replay = replayOf("seek");
        playAt(*replay, 100);
        QTRY_COMPARE(lastTime(*replay), 100.0);
        playAt(*replay, 110);
        QTRY_COMPARE(lastTime(*replay), 110.0);
        QTRY_COMPARE(log->loads, QList<int>({100, 110, 120}));
        QTest::qWait(20);

        // A short way back needs nothing new
        const int loads = log->loads.size();
        replay->session()->seek(105);
        QCOMPARE(lastTime(*replay), 105.0);
        QCOMPARE(log->loads.size(), loads);
        playAt(*replay, 107);
        QCOMPARE(lastTime(*replay), 107.0);

        replay->session()->seek(2000);
        QVERIFY(replay->messages().isEmpty());
        QTRY_COMPARE(lastTime(*replay), 2000.0);
        QCOMPARE(replay->messages().size(), 6);
        replay->session()->seek(50);
        QTRY_COMPARE(lastTime(*replay), 50.0);
    }
    void theOffsetAndSourceCanBeChosen()
    {
        const auto replay = replayOf("offset");
        playAt(*replay, 100);
        QTRY_COMPARE(lastTime(*replay), 100.0);
        replay->setOffset(2.5);
        QCOMPARE(lastTime(*replay), 97.0);
        replay->setOffset(-3);
        QTRY_COMPARE(lastTime(*replay), 103.0);
        QCOMPARE(SettingsManager::instance()->replayOffset(PlatformType::Twitch, "alpha"), -3.0);
        replay->setSource(ReplaySource::LocalLogs);
        QCOMPARE(log->kind, ReplaySource::LocalLogs);
        QTRY_COMPARE(lastTime(*replay), 103.0);
    }
    void closingThePlayerKeepsTheMessages()
    {
        const auto replay = replayOf("close");
        playAt(*replay, 100);
        QTRY_COMPARE(replay->messages().size(), 6);
        replay->session()->detach(&player);
        QVERIFY(replay->status().contains("Disconnected"));
        QCOMPARE(replay->messages().size(), 6);
        replay->session()->attach(&player);
        playAt(*replay, 101);
        QVERIFY(replay->status().isEmpty());
        QCOMPARE(replay->messages().size(), 7);
    }
    void errorsAreShown()
    {
        const auto replay = replayOf("error");
        log->error = "No chat";
        playAt(*replay, 100);
        QTRY_COMPARE(replay->status(), "No chat");
    }
    void aSeekTranslatesOnlyTheNewestMessages()
    {
        useFakeClaude(app->root(), R"(["Hello"])");
        SettingsManager::instance()->setTranslatesChat(PlatformType::Twitch, "alpha", true);
        const auto replay = replayOf("translate");
        playAt(*replay, 0);
        QSignalSpy translated(replay.get(), &ChatReplay::messageTranslated);
        QTRY_COMPARE_WITH_TIMEOUT(translated.count(), 1, 10000);
        QCOMPARE(replay->messages()[0].translation(), "Hello");

        // Known translations are used again
        replay->session()->seek(1000);
        replay->session()->seek(0);
        QTRY_COMPARE(replay->messages().size(), 1);
        QCOMPARE(replay->messages()[0].translation(), "Hello");
    }

    void theLocalLogIsReadFromTheTime()
    {
        const QString folder = app->root() + "/replay-logs";
        const QString channel = folder + "/twitch/alpha";
        QVERIFY(QDir().mkpath(channel));
        const QDate day(2026, 5, 1);
        for (int i = 0; i < 2; ++i) {
            QFile file(channel + '/' + day.addDays(i).toString("yyyy-MM-dd") + ".txt");
            QVERIFY(file.open(QIODevice::WriteOnly));
            for (int second = 0; second < 86400; second += 5)
                file.write(QString("[%1] Viewer: day %2 second %3\n").arg(QTime(0, 0).addSecs(second).toString("HH:mm:ss"))
                               .arg(i).arg(second).toUtf8());
        }
        auto* settings = SettingsManager::instance();
        settings->setChatLogPath(folder);
        settings->setRawLogPath(app->root() + "/no-raw-logs");
        Vod vod;
        vod.platform = PlatformType::Twitch;
        vod.start = QDateTime(day, QTime(23, 0));
        vod.duration = 7200;
        LogReplay logs(vod, "alpha");

        const auto load = [&](const QDateTime& from, bool withEarlier) {
            std::optional<ReplayPage> page;
            logs.load(from.toMSecsSinceEpoch(), withEarlier, [&](const ReplayPage& loaded) { page = loaded; });
            [&] { QTRY_VERIFY(page); }();
            return page.value_or(ReplayPage());
        };
        ReplayPage page = load(QDateTime(day, QTime(23, 59, 48)), false);
        QCOMPARE(page.messages.size(), 2);
        QCOMPARE(page.messages[0].rawContent(), "day 0 second 86390");
        QVERIFY(!page.isEnd);
        page = load(QDateTime::fromMSecsSinceEpoch(page.next), false);  // Midnight
        QCOMPARE(page.messages[0].rawContent(), "day 1 second 0");

        page = load(QDateTime(day, QTime(12, 0, 1)), true);
        const auto first = std::find_if(page.messages.cbegin(), page.messages.cend(),
                                        [](const ChatMessage& message) { return message.rawContent() == "day 0 second 43205"; });
        QVERIFY(first != page.messages.cend());
        QVERIFY(first - page.messages.cbegin() > 100);
        QCOMPARE((first - 1)->rawContent(), "day 0 second 43200");

        vod.start = QDateTime(QDate(2025, 1, 1), QTime(12, 0));
        LogReplay none(vod, "alpha");
        QString error;
        none.load(vod.start.toMSecsSinceEpoch(), false, [&](const ReplayPage& loaded) { error = loaded.error; });
        QTRY_VERIFY(error.contains("no local log"));
    }
    void rawLogsAreReadFromTheTime_data()
    {
        QTest::addColumn<PlatformType>("platform");
        QTest::newRow("Twitch") << PlatformType::Twitch;
        QTest::newRow("Kick") << PlatformType::Kick;
    }
    void rawLogsAreReadFromTheTime()
    {
        QFETCH(PlatformType, platform);
        const bool isKick = platform == PlatformType::Kick;
        const QString folder = app->root() + "/replay-raw-logs";
        const QString channel = folder + (isKick ? "/kick/alpha" : "/twitch/alpha");
        QVERIFY(QDir().mkpath(channel));
        const QDateTime noon(QDate(2026, 5, 1), QTime(12, 0));
        QFile file(channel + "/2026-05-01" + (isKick ? ".jsonl" : ".txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        // The lines between have no time, like most events
        const QByteArray other = isKick ? R"({"event":"App\\Events\\ChatroomUpdatedEvent","data":"{}"})"
                                        : ":viewer!viewer@viewer.tmi.twitch.tv JOIN #alpha";
        for (int second = 0; second < 7200; second += 2) {
            const QDateTime time = noon.addSecs(second).toUTC();
            const QString text = QString("second %1").arg(second);
            if (isKick) {
                const QJsonObject message{{"id", QString("id-%1").arg(second)}, {"content", text},
                                          {"created_at", time.toString(Qt::ISODate)},
                                          {"sender", QJsonObject{{"id", 5}, {"username", "Viewer"}}}};
                const QString data = QJsonDocument(message).toJson(QJsonDocument::Compact);
                file.write(QJsonDocument(QJsonObject{{"event", "App\\Events\\ChatMessageEvent"}, {"data", data}})
                               .toJson(QJsonDocument::Compact));
            } else {
                file.write(QString("@display-name=Viewer;id=id-%1;tmi-sent-ts=%2;user-id=5 "
                                   ":viewer!viewer@viewer.tmi.twitch.tv PRIVMSG #alpha :%3")
                               .arg(second).arg(time.toMSecsSinceEpoch()).arg(text).toUtf8());
            }
            file.write('\n' + other + '\n' + other + '\n');
            if (second == 4000 && !isKick)
                file.write(QString("@tmi-sent-ts=%1 :tmi.twitch.tv CLEARCHAT #alpha\n").arg(time.toMSecsSinceEpoch()).toUtf8());
        }
        file.close();

        auto* settings = SettingsManager::instance();
        settings->setRawLogPath(folder);
        Vod vod;
        vod.platform = platform;
        vod.start = noon;
        vod.duration = 7200;
        LogReplay logs(vod, "alpha");
        const auto load = [&](int second, bool withEarlier) {
            std::optional<ReplayPage> page;
            logs.load(noon.addSecs(second).toMSecsSinceEpoch(), withEarlier, [&](const ReplayPage& loaded) { page = loaded; });
            [&] { QTRY_VERIFY(page); }();
            return page.value_or(ReplayPage());
        };
        for (int second : {0, 1, 3001, 7198}) {
            const ReplayPage page = load(second, false);
            QVERIFY(!page.messages.isEmpty());
            QCOMPARE(page.messages[0].rawContent(), QString("second %1").arg((second + 1) / 2 * 2));
            QCOMPARE(page.messages[0].timestamp(), noon.addSecs((second + 1) / 2 * 2));
        }
        // A cleared chat keeps its messages, as they were there at the time
        const ReplayPage page = load(4003, true);
        const auto has = [&](int second) {
            return std::any_of(page.messages.cbegin(), page.messages.cend(), [&](const ChatMessage& message) {
                return message.rawContent() == QString("second %1").arg(second);
            });
        };
        QVERIFY(has(3998) && has(4000) && has(4002) && has(4004));
    }
};

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    TestVodData test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_vod_data.moc"
