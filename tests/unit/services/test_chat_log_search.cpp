#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include "core/color_utils.h"
#include "services/badge_cache.h"
#include "services/chat_log_search.h"

class TestChatLogSearch : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;

    QString plainRoot() const { return m_dir->path() + "/logs"; }
    QString rawRoot() const { return m_dir->path() + "/raw-logs"; }

    void write(const QString& path, const QStringList& lines) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        for (const auto& line : lines) file.write(line.toUtf8() + '\n');
    }
    static QString twitchLine(const QString& id, const QString& user, const QString& text, const QDateTime& time) {
        return QString("@badge-info=;badges=;color=#123456;display-name=%1;emotes=;id=%2;room-id=99;"
                       "tmi-sent-ts=%3;user-id=7 :%4!%4@%4.tmi.twitch.tv PRIVMSG #alpha :%5")
            .arg(user, id).arg(time.toMSecsSinceEpoch()).arg(user.toLower(), text);
    }
    static QString kickLine(const QString& id, const QString& user, const QString& text, const QDateTime& time) {
        const QJsonObject data{{"id", id}, {"content", text}, {"type", "message"},
            {"created_at", time.toUTC().toString(Qt::ISODate)},
            {"sender", QJsonObject{{"id", 5}, {"username", user}, {"slug", user.toLower()},
                {"identity", QJsonObject{{"color", "#FFD899"}, {"badges", QJsonArray()}}}}}};
        return QJsonDocument(QJsonObject{{"event", "App\\Events\\ChatMessageEvent"},
            {"data", QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))}}).toJson(QJsonDocument::Compact);
    }
    LogSearchResult search(const MessageQuery& query, int limit = 1000) const {
        std::atomic_bool cancelled = false;
        return searchChatLogs({query, {plainRoot(), rawRoot(), {}}, limit, {}}, cancelled);
    }
    static QStringList contents(const LogSearchResult& result) {
        QStringList list;
        for (const auto& entry : result.entries) list.append(entry.message.rawContent());
        return list;
    }
    QStringList find(const QString& input) const { return contents(search(MessageQuery(input))); }
    static MessageQuery text(const QString& text) { return MessageQuery(text); }

private slots:
    void initTestCase() { BadgeCache::instance(); }
    void init() { m_dir = std::make_unique<QTemporaryDir>(); }

    void plainLogHasStableColorsAndNoEvents() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] Anna: hello there",
            "[10:00:01] * Anna waves hello",
            "[10:00:02] *** hello was timed out",
            "[10:00:03] Bob: nothing"});
        const auto result = search(text("HELLO"));
        QCOMPARE(contents(result), QStringList({"hello there", "waves hello"}));
        const auto& message = result.entries.first().message;
        QVERIFY(!result.entries.first().fromRawLog);
        QCOMPARE(message.user().displayName(), QString("Anna"));
        QCOMPARE(message.user().color(), ColorUtils::defaultTwitchColor("Anna"));
        QCOMPARE(message.timestamp(), QDateTime(QDate(2026, 3, 1), QTime(10, 0)));
        QCOMPARE(result.entries.last().message.messageType(), MessageType::Action);
        QCOMPARE(search(text("hello")).entries.first().message.id(), message.id());
    }
    void rawLogsKeepColorsAndReplacePlainCopies() {
        const QDateTime time(QDate(2026, 3, 1), QTime(10, 0));
        write(rawRoot() + "/twitch/alpha/2026-03-01.txt", {
            ":tmi.twitch.tv 001 nick :Welcome", twitchLine("m1", "Anna", "pog one", time)});
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] Anna: pog one", "[10:00:05] Anna: pog before raw logging"});
        const auto result = search(text("pog"));
        QCOMPARE(contents(result), QStringList({"pog one", "pog before raw logging"}));
        QVERIFY(result.entries.first().fromRawLog);
        QCOMPARE(result.entries.first().message.user().color(), QColor("#123456"));
        QCOMPARE(result.entries.first().message.channelId(), QString("99"));
        QVERIFY(!result.entries.last().fromRawLog);
    }
    void kickRawLog() {
        const QDateTime time(QDate(2026, 3, 1), QTime(10, 0));
        write(rawRoot() + "/kick/bravo/2026-03-01.jsonl", {
            R"({"event":"pusher:ping","data":"{}"})",
            kickLine("k1", "Anna", QString::fromUtf8("schöner tag"), time),
            kickLine("k2", "Bob", "other", time)});
        // JSON may escape the umlaut, so only the plain words can be looked up directly
        const auto result = search(text(QString::fromUtf8("SCHÖNER Tag")));
        QCOMPARE(result.entries.size(), 1);
        QCOMPARE(result.entries.first().message.timestamp(), time);
        QCOMPARE(result.entries.first().channel.name, QString("bravo"));
    }
    void findsTextWithoutAsciiLetters() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] A: nothing", QString::fromUtf8("[10:00:01] A: Über"), QString::fromUtf8("[10:00:02] A: 🎉")});
        // Kick escapes it in the JSON
        const QDateTime later(QDate(2026, 3, 1), QTime(11, 0));
        write(rawRoot() + "/kick/bravo/2026-03-01.jsonl",
              {kickLine("k1", "B", "UMLAUTber", later).replace("UMLAUT", "\\\\u00dc")});
        QCOMPARE(contents(search(text(QString::fromUtf8("ü")))),
                 QStringList({QString::fromUtf8("Über"), QString::fromUtf8("Über")}));
        QCOMPARE(search(text(QString::fromUtf8("🎉"))).entries.size(), 1);
    }
    void userMatchesTheWholeNameOrAPattern() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] Anna: one", "[10:00:01] Annabel: two", "[10:00:02] Bob: hi Anna",
            "[10:00:03] Joanna: three", "[10:00:04] john-paul-iii: four", QString::fromUtf8("[10:00:05] Über: five")});
        QCOMPARE(find("from:anna"), QStringList({"one"}));
        QCOMPARE(find("from:*anna*"), QStringList({"one", "two", "three"}));
        QCOMPARE(find("from:anna*"), QStringList({"one", "two"}));
        QCOMPARE(find("from:j*iii"), QStringList({"four"}));
        QCOMPARE(find("from:a.na"), QStringList());
        QCOMPARE(find("from:bob anna"), QStringList({"hi Anna"}));
        QCOMPARE(find("from:bob from:anna"), QStringList({"one", "hi Anna"}));
        QCOMPARE(find(QString::fromUtf8("from:über from:bob")), QStringList({"hi Anna", "five"}));
    }
    void findsEveryWordInAnyOrder() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] A: a loud keyboard", "[10:00:01] A: my keyboard is loud", "[10:00:02] A: keyboard",
            "[10:00:03] keyboard: so loud"});
        QCOMPARE(find("loud keyboard"), QStringList({"a loud keyboard", "my keyboard is loud"}));
        QCOMPARE(find("\"loud keyboard\""), QStringList({"a loud keyboard"}));
    }
    void mentions() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {
            "[10:00:00] A: hi @Anna, hello", "[10:00:01] A: hi @annabel", "[10:00:02] A: hi anna",
            "[10:00:03] Anna: @bob hi", "[10:00:04] A: @anna's", "[10:00:05] A: @anna-lena"});
        QCOMPARE(find("mentions:anna"), QStringList({"hi @Anna, hello", "@anna's"}));
        QCOMPARE(find("mentions:anna*").size(), 4);
        QCOMPARE(find("mentions:*nn* mentions:bob").size(), 5);
        QCOMPARE(find("mentions:bob from:anna"), QStringList({"@bob hi"}));
    }
    void filtersChannelsAndTime() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {"[10:00:00] A: x alpha"});
        write(plainRoot() + "/twitch/bravo/2026-03-02.txt", {"[10:00:00] A: x bravo", "[12:00:00] A: x late"});
        write(plainRoot() + "/kick/bravo/2026-03-03.txt", {"[10:00:00] A: x kick"});
        QCOMPARE(loggedChannels({plainRoot(), rawRoot(), {}}).size(), 3);
        QCOMPARE(contents(search(text("x"))), QStringList({"x alpha", "x bravo", "x late", "x kick"}));

        QCOMPARE(find("x in:alpha in:kick/bravo"), QStringList({"x alpha", "x kick"}));
        QCOMPARE(find("x in:bravo"), QStringList({"x bravo", "x late", "x kick"}));
        QCOMPARE(find("x in:*lph*"), QStringList({"x alpha"}));
        QCOMPARE(find("in:alpha"), QStringList({"x alpha"}));  // No word needed
        QCOMPARE(find("x in:unknown"), QStringList());
        QCOMPARE(find("x after:2026-03-01T11:00 before:2026-03-02T11:00"), QStringList({"x bravo"}));
        QCOMPARE(find("x during:2026-03-02"), QStringList({"x bravo", "x late"}));
        QCOMPARE(find("x before:2026-03-02"), QStringList({"x alpha"}));
        QCOMPARE(find("x during:24h"), QStringList());

        const auto logged = loggedChannels({plainRoot(), rawRoot(), {}});
        QCOMPARE(channelModifierValue({PlatformType::Twitch, "alpha"}, logged), QString("alpha"));
        QCOMPARE(channelModifierValue({PlatformType::Kick, "bravo"}, logged), QString("kick/bravo"));
    }
    void limitKeepsTheNewest() {
        QStringList lines;
        for (int i = 0; i < 30; ++i) lines.append(QString("[10:00:%1] A: x%2").arg(i, 2, 10, QChar('0')).arg(i));
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", lines);
        write(plainRoot() + "/twitch/alpha/2026-03-02.txt", {"[09:00:00] A: x new"});
        const auto result = search(text("x"), 3);
        QCOMPARE(contents(result), QStringList({"x28", "x29", "x new"}));
        QVERIFY(result.limited);
        QVERIFY(!search(text("x"), 31).limited);
    }
    void findsEveryLineAcrossBlocks() {
        // Larger than one block, so lines at the block borders must neither vanish nor repeat
        const QString filler(200, 'z');
        QStringList lines;
        for (int i = 0; i < 45000; ++i)
            lines.append(QString("[10:00:00] A: %1 %2%3").arg(i).arg(i % 1000 ? "" : "needle ").arg(filler));
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", lines);
        const auto result = search(text("needle"));
        QCOMPARE(result.entries.size(), 45);
        for (int i = 0; i < 45; ++i)
            QVERIFY(result.entries[i].message.rawContent().startsWith(QString::number(i * 1000) + " "));
        QCOMPARE(search(text("z"), 100000).entries.size(), 45000);
    }
    void cancelledSearchStops() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {"[10:00:00] A: x"});
        std::atomic_bool cancelled = true;
        QVERIFY(searchChatLogs({text("x"), {plainRoot(), rawRoot(), {}}, 10, {}}, cancelled).entries.isEmpty());
    }
};
QTEST_MAIN(TestChatLogSearch)
#include "test_chat_log_search.moc"
