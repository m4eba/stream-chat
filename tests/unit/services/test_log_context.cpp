#include <QtTest/QtTest>
#include "services/badge_cache.h"
#include "services/log_context.h"

class TestLogContext : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    const NamedChannel m_alpha{PlatformType::Twitch, "alpha"};

    QString plainRoot() const { return m_dir->path() + "/logs"; }
    QString rawRoot() const { return m_dir->path() + "/raw-logs"; }
    static QDateTime at(int hour, int minute, int second = 0, int day = 2) {
        return QDateTime(QDate(2026, 3, day), QTime(hour, minute, second));
    }
    void write(const QString& path, const QStringList& lines) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        file.write((lines.join('\n') + '\n').toUtf8());
    }
    static QString rawLine(const QString& id, const QString& user, const QString& text, const QDateTime& time) {
        return QString("@display-name=%1;id=%2;room-id=99;tmi-sent-ts=%3;user-id=7 :%4!%4@%4.tmi.twitch.tv PRIVMSG #alpha :%5")
            .arg(user, id).arg(time.toMSecsSinceEpoch()).arg(user.toLower(), text);
    }
    LogEntry message(const QString& id, const QString& user, const QString& text, const QDateTime& time) const {
        ChatMessage message(id, "99", ChatUser("7", user.toLower(), user, PlatformType::Twitch), text, PlatformType::Twitch);
        message.setTimestamp(time);
        return {message, m_alpha, true};
    }
    LogContext find(const LogEntry& anchor, int count) const {
        return findLogContext(anchor, count, {plainRoot(), rawRoot(), {}}, {});
    }
    static QStringList contents(const QList<LogEntry>& entries) {
        QStringList list;
        for (const auto& entry : entries) list.append(entry.message.rawContent());
        return list;
    }

private slots:
    void initTestCase() { BadgeCache::instance(); }
    void init() { m_dir = std::make_unique<QTemporaryDir>(); }

    void findsThePlaceInALargeFile() {
        QStringList lines;
        for (int i = 0; i < 20000; ++i) {
            // Four messages a second, and lines without one
            lines.append(QString("[%1] Anna: message %2").arg(QTime(8, 0).addSecs(i / 4).toString("HH:mm:ss")).arg(i));
            if (i % 5 == 0) lines.append(QString("[%1] *** someone was timed out").arg(QTime(8, 0).addSecs(i / 4).toString("HH:mm:ss")));
        }
        write(plainRoot() + "/twitch/alpha/2026-03-02.txt", lines);
        for (const int i : {10, 777, 9999, 15002, 19990}) {
            const auto context = find(message("live", "Anna", QString("message %1").arg(i), at(8, 0).addSecs(i / 4)), 3);
            QCOMPARE(contents(context.before), QStringList({QString("message %1").arg(i - 3), QString("message %1").arg(i - 2), QString("message %1").arg(i - 1)}));
            QCOMPARE(contents(context.after), QStringList({QString("message %1").arg(i + 1), QString("message %1").arg(i + 2), QString("message %1").arg(i + 3)}));
        }
        QCOMPARE(find(message("live", "Anna", "message 1", at(8, 0)), 3).before.size(), 1);
        QCOMPARE(find(message("live", "Anna", "message 19998", at(8, 0).addSecs(4999)), 3).after.size(), 1);
    }
    void prefersTheRawLogAndAddsWhatItLacks() {
        write(rawRoot() + "/twitch/alpha/2026-03-02.txt", {
            ":tmi.twitch.tv 001 nick :Welcome", rawLine("r1", "Anna", "one", at(10, 0, 1)),
            rawLine("r2", "Bob", "two", at(10, 0, 3)), rawLine("r3", "Anna", "three", at(10, 0, 9))});
        write(plainRoot() + "/twitch/alpha/2026-03-02.txt", {
            "[10:00:01] Anna: one", "[10:00:03] Bob: two", "[10:00:05] me: my own", "[10:00:09] Anna: three"});
        const auto context = find(message("r2", "Bob", "two", at(10, 0, 3)), 10);
        QCOMPARE(contents(context.before), QStringList({"one"}));
        QCOMPARE(contents(context.after), QStringList({"my own", "three"}));
        QCOMPARE(context.before.first().message.id(), QString("r1"));
        QVERIFY(context.after.last().fromRawLog);
    }
    void continuesInTheNeighborDay() {
        write(plainRoot() + "/twitch/alpha/2026-03-01.txt", {"[23:59:57] Anna: far", "[23:59:58] Anna: near"});
        write(plainRoot() + "/twitch/alpha/2026-03-02.txt", {"[00:00:01] Bob: here", "[00:00:02] Anna: after"});
        const auto context = find(message("x", "Bob", "here", at(0, 0, 1)), 1);
        QCOMPARE(contents(context.before), QStringList({"near"}));
        QCOMPARE(contents(context.after), QStringList({"after"}));
    }
    void messagesThatAreNotInTheLog() {
        QVERIFY(find(message("x", "Bob", "here", at(10, 0)), 5).before.isEmpty());  // No folder
        write(rawRoot() + "/twitch/alpha/2026-03-02.txt", {
            rawLine("r1", "Anna", "one", at(10, 0, 1)), rawLine("r2", "Anna", "two", at(10, 0, 9))});
        const auto own = find(message("sent_1", "me", "my own", at(10, 0, 5)), 5);
        QCOMPARE(contents(own.before), QStringList({"one"}));
        QCOMPARE(contents(own.after), QStringList({"two"}));
        const auto later = find(message("sent_2", "me", "logging was off", at(15, 0)), 5);
        QVERIFY(later.before.isEmpty() && later.after.isEmpty());
    }
    void insertsOnlyWhatIsMissing() {
        QList<LogEntry> list{message("m1", "Anna", "1", at(10, 0, 1)), message("m4", "Anna", "4", at(10, 0, 4)),
                             message("m6", "Anna", "6", at(10, 0, 6)), message("m9", "Anna", "9", at(10, 0, 9))};
        // The plain log names the same message differently
        auto plainSix = message("file:60", "Anna", "6", at(10, 0, 6));
        plainSix.fromRawLog = false;
        const LogContext context{{message("m1", "Anna", "1", at(10, 0, 1)), message("m2", "Bob", "2", at(10, 0, 2)), message("m3", "Bob", "3", at(10, 0, 3))},
                                 {message("m5", "Bob", "5", at(10, 0, 5)), plainSix, message("m7", "Bob", "7", at(10, 0, 7))}};
        insertLogContext(list, 1, context);
        QCOMPARE(contents(list), QStringList({"1", "2", "3", "4", "5", "6", "7", "9"}));
        QCOMPARE(list[5].message.id(), QString("m6"));
        insertLogContext(list, 3, context);
        QCOMPARE(list.size(), 8);
    }
};
QTEST_GUILESS_MAIN(TestLogContext)
#include "test_log_context.moc"
