#include <QtTest>
#include <ctime>
#include "helpers/desktop_test_harness.h"
#include "providers/kick/kick_chat_provider.h"
#include "services/chat_connection_manager.h"
#include "services/chat_history.h"
#include "services/settings_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"
#include "ui/flow_tab_bar.h"

// Messages of an earlier run, read back from the log files
class TestRestoredMessages : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    std::unique_ptr<QTemporaryDir> logs;
    const QDate today = QDate::currentDate();

    void write(const QString& path, const QStringList& lines) {
        const QString full = logs->path() + "/" + path;
        QVERIFY(QDir().mkpath(QFileInfo(full).path()));
        QFile file(full);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write((lines.join('\n') + '\n').toUtf8());
    }
    static QString day(const QDate& date) { return date.toString("yyyy-MM-dd"); }
    static QString twitchLine(const QString& id, const QString& text, const QDate& date = QDate::currentDate()) {
        return QString("@id=%1;user-id=42;display-name=Viewer;tmi-sent-ts=%2 "
                       ":viewer!viewer@localhost PRIVMSG #alpha :%3")
            .arg(id).arg(QDateTime(date, QTime(0, 0, 5)).toMSecsSinceEpoch()).arg(text);
    }
    static QString kickLine(const QString& event, const QJsonObject& data) {
        const QJsonObject frame{{"event", "App\\Events\\" + event}, {"channel", "chatrooms.1.v2"},
            {"data", QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))}};
        return QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact));
    }
    static QStringList texts(const QList<ChatMessage>& messages) {
        QStringList result;
        for (const auto& message : messages) result << message.rawContent();
        return result;
    }
    static const QList<ChatMessage>& alpha() {
        return ChatConnectionManager::instance()->messages({PlatformType::Twitch, "alpha", 0});
    }
    static void useLogs(bool raw, bool chat) {
        SettingsManager::instance()->setEnableRawLogging(raw);
        SettingsManager::instance()->setEnableChatLogging(chat);
    }
private slots:
    void initTestCase() {
        qputenv("TZ", "Asia/Tokyo");  // Not UTC, which Kick sends
        tzset();
        app = std::make_unique<DesktopTestHarness>();
    }
    void init() {
        logs = std::make_unique<QTemporaryDir>();
        SettingsManager::instance()->setRawLogPath(logs->path() + "/raw");
        SettingsManager::instance()->setChatLogPath(logs->path() + "/chat");
    }
    void cleanup() {
        useLogs(false, false);
        app->clear();
        QTRY_VERIFY(ChatConnectionManager::instance()->allConnectionKeys().isEmpty());
    }
    void aChatStartsWithItsLoggedMessagesWithoutCountingThemAsNew() {
        write("raw/twitch/alpha/" + day(today) + ".txt",
              {":tmi.twitch.tv 001 justinfan1 :Welcome", "PING :tmi.twitch.tv",
               twitchLine("old-1", "first"), twitchLine("old-2", "removed by a moderator"),
               "@login=viewer;target-msg-id=old-2 :tmi.twitch.tv CLEARMSG #alpha :removed by a moderator",
               "@id=raid-1;msg-id=raid;system-msg=15\\sraiders\\shave\\sjoined;tmi-sent-ts=1000 :tmi.twitch.tv USERNOTICE #alpha",
               twitchLine("old-3", "last one")});
        useLogs(true, false);
        const int tab = app->open("alpha");
        app->open("bravo");  // Leaves alpha in the background
        QTRY_COMPARE(alpha().size(), 4);
        QTRY_VERIFY(app->connected("alpha"));
        QCOMPARE(texts(alpha()), QStringList({"first", "removed by a moderator", "15 raiders have joined", "last one"}));
        QVERIFY(alpha()[1].isDeleted() && !alpha()[0].isDeleted());
        QCOMPARE(alpha()[2].messageType(), MessageType::Raid);
        QCOMPARE(alpha()[2].timestamp(), QDateTime::fromMSecsSinceEpoch(1000));
        for (const auto& message : alpha()) QVERIFY(message.isRestored());
        QVERIFY(alpha().last().isLastRestored() && !alpha().first().isLastRestored());
        QCOMPARE(app->tabs()->tabBar()->tabActivity(tab), TabActivity::None);

        app->publish("alpha", "live");
        QTRY_COMPARE(alpha().size(), 5);
        QVERIFY(!alpha().last().isRestored());
        QTRY_COMPARE(app->tabs()->tabBar()->tabActivity(tab), TabActivity::Messages);
    }
    void theViewShowsThemAndLogsThemOnlyOnce() {
        const QString path = "raw/twitch/alpha/" + day(today) + ".txt";
        write(path, {twitchLine("old-1", "first"), twitchLine("old-1", "first"), twitchLine("old-2", "second")});
        useLogs(true, false);
        app->open("alpha");
        auto* view = app->tabs()->findChild<ChatPaintView*>();
        QVERIFY(view);
        QTRY_COMPARE(view->messageCount(), 2);
        app->publish("alpha", "live");
        QTRY_COMPARE(view->messageCount(), 3);

        QFile file(logs->path() + "/" + path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll().count("second"), 1);
    }
    void nothingIsRestoredWhileLoggingIsOff() {
        write("raw/twitch/alpha/" + day(today) + ".txt", {twitchLine("old-1", "first")});
        write("chat/twitch/alpha/" + day(today) + ".txt", {"[10:00:00] Viewer: first"});
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        QVERIFY(alpha().isEmpty());
    }
    void onlyTheEndOfALongLogIsRead() {
        QStringList lines;
        for (int i = 0; i < 5000; ++i) lines << twitchLine(QString::number(i), QString("text %1").arg(i));
        write("raw/twitch/alpha/" + day(today) + ".txt", lines);
        useLogs(true, false);
        app->open("alpha");
        QTRY_COMPARE(alpha().size(), ChatHistory::MAX_MESSAGES);
        QCOMPARE(alpha().first().rawContent(), QString("text 4900"));
        QCOMPARE(alpha().last().rawContent(), QString("text 4999"));
    }
    void theDayBeforeIsUsedButNotALongGoneVisit() {
        const QDate newest = today.addDays(-3);
        write("raw/twitch/alpha/" + day(today.addDays(-90)) + ".txt", {twitchLine("1", "long ago")});
        write("raw/twitch/alpha/" + day(newest.addDays(-1)) + ".txt", {twitchLine("2", "evening")});
        write("raw/twitch/alpha/" + day(newest) + ".txt", {twitchLine("3", "morning")});
        write("raw/twitch/alpha/" + day(today) + ".txt", {"PING :tmi.twitch.tv"});
        useLogs(true, false);
        app->open("alpha");
        QTRY_COMPARE(texts(alpha()), QStringList({"evening", "morning"}));
    }
    void aClearedChatStaysCleared() {
        write("raw/twitch/alpha/" + day(today) + ".txt",
              {twitchLine("1", "gone"), ":tmi.twitch.tv CLEARCHAT #alpha", twitchLine("2", "kept"),
               "@ban-duration=600;target-user-id=42 :tmi.twitch.tv CLEARCHAT #alpha :viewer"});
        useLogs(true, false);
        app->open("alpha");
        QTRY_COMPARE(texts(alpha()), QStringList({"kept"}));
    }
    void thePlainLogIsUsedWithoutARawOne() {
        write("chat/twitch/alpha/" + day(today.addDays(-1)) + ".txt",
              {"[10:00:00] Viewer: hello: there", "[10:00:01] *** Viewer was banned",
               "[10:00:02] * Viewer waves", "broken line"});
        useLogs(true, true);
        app->open("alpha");
        QTRY_COMPARE(texts(alpha()), QStringList({"hello: there", "waves"}));
        QCOMPARE(alpha()[0].user().displayName(), QString("Viewer"));
        QCOMPARE(alpha()[0].timestamp(), QDateTime(today.addDays(-1), QTime(10, 0)));
        QCOMPARE(alpha()[1].messageType(), MessageType::Action);
    }
    void kickMessagesAreRestoredWithEmotesAndLocalTime() {
        const QJsonObject sender{{"id", 7}, {"username", "Viewer"}, {"slug", "viewer"}};
        write("raw/kick/kicker/" + day(today) + ".jsonl",
              {kickLine("ChatMessageEvent", {{"id", "k1"}, {"content", "[emote:37226:KEKW] hi"},
                                             {"created_at", "2026-12-18T14:13:43+00:00"}, {"sender", sender}}),
               kickLine("ChatMessageEvent", {{"id", "k2"}, {"content", "bad"}, {"sender", sender}}),
               kickLine("MessageDeletedEvent", {{"message", QJsonObject{{"id", "k2"}}}}), "not json"});
        useLogs(true, false);
        KickChatProvider provider;
        QSignalSpy live(&provider, &ChatProvider::messageReceived);
        const auto messages = ChatHistory::load(&provider, "Kicker");
        QCOMPARE(texts(messages), QStringList({"KEKW hi", "bad"}));
        QCOMPARE(messages[0].nativeEmotes().size(), 1);
        QVERIFY(messages[1].isDeleted());
        QVERIFY(live.isEmpty());

        MessageLayout layout(messages[0]);
        layout.layout(400, 28, 10, true, false);
        QVERIFY2(layout.getSelectedText(0, 1000).contains("23:13"), qPrintable(layout.getSelectedText(0, 1000)));
    }
    void theLastOneIsFollowedByADivider() {
        ChatMessage message("1", "alpha", ChatUser("1", "viewer", "Viewer", PlatformType::Twitch),
                            "hello", PlatformType::Twitch);
        const auto draw = [&message](ChatMessage::Restored restored) {
            message.setRestored(restored);
            MessageLayout layout(message);
            layout.layout(400, 28, 10, false, false);
            QImage image(400, layout.height(), QImage::Format_RGB32);
            image.fill(Qt::black);
            QPainter painter(&image);
            layout.paint(painter, 0, 0, 0);
            return image;
        };
        const QImage live = draw(ChatMessage::Restored::No);
        const QImage dimmed = draw(ChatMessage::Restored::Yes);
        const QImage last = draw(ChatMessage::Restored::Last);
        QCOMPARE(dimmed.size(), live.size());
        QVERIFY(dimmed != live);
        QVERIFY(last.height() > live.height());
        QCOMPARE(last.copy(dimmed.rect()), dimmed);
        QImage empty(400, last.height() - live.height(), QImage::Format_RGB32);
        empty.fill(Qt::black);
        QVERIFY(last.copy(0, live.height(), 400, empty.height()) != empty);
    }
    void waitingMessagesAreNotShownTwice() {
        ChatMessage message("1", "alpha", ChatUser("1", "viewer", "Viewer", PlatformType::Twitch),
                            "hello", PlatformType::Twitch);
        ChatPaintView view;
        view.addMessage(message);
        view.refreshMessages({message});
        QTest::qWait(200);
        QCOMPARE(view.messageCount(), 1);
    }
};
QTEST_MAIN(TestRestoredMessages)
#include "test_restored_messages.moc"
