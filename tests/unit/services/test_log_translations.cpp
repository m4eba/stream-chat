#include <QtTest/QtTest>
#include "services/badge_cache.h"
#include "services/chat_log_search.h"
#include "services/chat_logger.h"
#include "services/log_context.h"
#include "services/settings_manager.h"

// Speech and translations in the search, and around its results
class TestLogTranslations : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;

    LogPaths paths() const { return {m_dir->path() + "/logs", m_dir->path() + "/raw-logs", m_dir->path() + "/transcripts"}; }
    static void write(const QString& path, const QStringList& lines) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        file.write((lines.join('\n') + '\n').toUtf8());
    }
    void chat(const QString& name, const QStringList& lines) { write(paths().chat + "/twitch/alpha/" + name, lines); }
    void speech(const QString& name, const QStringList& lines) { write(paths().transcripts + "/twitch/alpha/" + name, lines); }
    static QString rawLine(const QString& id, const QString& user, const QString& text, const QDateTime& time) {
        return QString("@display-name=%1;id=%2;room-id=99;tmi-sent-ts=%3;user-id=7 :%4!%4@%4.tmi.twitch.tv PRIVMSG #alpha :%5")
            .arg(user, id).arg(time.toMSecsSinceEpoch()).arg(user.toLower(), text);
    }
    LogSearchResult search(const QString& input, int limit = 1000) const {
        std::atomic_bool cancelled = false;
        return searchChatLogs({MessageQuery(input), paths(), limit, {}}, cancelled);
    }
    // "text|translation" of each, with a * in front of speech
    static QStringList shown(const QList<LogEntry>& entries) {
        QStringList list;
        for (const auto& entry : entries) {
            const bool isSpeech = entry.message.messageType() == MessageType::Speech;
            list.append((isSpeech ? "*" : "") + entry.message.rawContent() + "|" + entry.message.translation());
        }
        return list;
    }
    QStringList find(const QString& input) const { return shown(search(input).entries); }

private slots:
    void initTestCase() { BadgeCache::instance(); }
    void init() { m_dir = std::make_unique<QTemporaryDir>(); }

    void readsWhatTheLoggerWrites() {
        auto* settings = SettingsManager::instance();
        settings->setChatLogPath(paths().chat);
        settings->setTranscriptLogPath(paths().transcripts);
        settings->setEnableChatLogging(true);
        settings->setEnableTranscriptLogging(true);
        auto* logger = ChatLogger::instance();
        const QDateTime time(QDate::currentDate(), QTime(12, 30, 5, 320));
        for (const auto type : {MessageType::Chat, MessageType::Action}) {
            ChatMessage message(QString::number(int(type)), "99", ChatUser("1", "anna", "Anna", PlatformType::Twitch),
                                "Buenas noches", PlatformType::Twitch);
            message.setMessageType(type);
            message.setTimestamp(time.addSecs(int(type)));
            logger->logMessage(PlatformType::Twitch, "Alpha", message);
            logger->logChatTranslation(PlatformType::Twitch, "Alpha", message, "English (US)", "Good evening");
        }
        logger->logCaptionTranslation(PlatformType::Twitch, "Alpha", time, {}, "Hola a todos");
        logger->logCaptionTranslation(PlatformType::Twitch, "Alpha", time, "English (US)", "Hello everyone");
        settings->setEnableChatLogging(false);
        settings->setEnableTranscriptLogging(false);

        QCOMPARE(find("evening"), QStringList({"Buenas noches|Good evening", "Buenas noches|Good evening"}));
        QCOMPARE(find("buenas"), find("evening"));
        QCOMPARE(find("hola"), QStringList({"*Hola a todos|Hello everyone"}));
        QCOMPARE(find("EVERYONE"), find("hola"));
        QCOMPARE(find("in:alpha").size(), 3);
    }
    void speechHasATimeButNoName() {
        speech("2026-03-01-stream.txt", {"[10:00:00.250] Note: hello there", "[10:00:00.900] Hello again", "broken hello"});
        chat("2026-03-01.txt", {"[10:00:00] Anna: hello", "[10:00:01] Anna: hello late"});
        const auto result = search("hello");
        QCOMPARE(shown(result.entries), QStringList({"hello|", "*Note: hello there|", "*Hello again|", "hello late|"}));
        QCOMPARE(result.entries[1].message.timestamp(), QDateTime(QDate(2026, 3, 1), QTime(10, 0, 0, 250)));
        QVERIFY(result.entries[1].message.user().shownName().isEmpty());
        QCOMPARE(find("hello from:note"), QStringList());
        QCOMPARE(find("hello from:*").size(), 2);
        QCOMPARE(find("hello type:chat"), QStringList({"hello|", "hello late|"}));
        QCOMPARE(find("type:speech"), QStringList({"*Note: hello there|", "*Hello again|"}));
        QCOMPARE(find("type:speech in:bravo"), QStringList());
        QCOMPARE(search("hello", 1).entries.first().message.rawContent(), QString("hello late"));
    }
    void channelsWithOnlySpeechAreListed() {
        speech("2026-03-01-stream.txt", {"[10:00:00.250] hello"});
        QCOMPARE(loggedChannels(paths()).size(), 1);
        QCOMPARE(find("in:alpha"), QStringList({"*hello|"}));
    }
    void speechIsJoinedByItsExactTime() {
        speech("2026-03-01-stream.txt", {"[10:00:00.100] eins", "[10:00:00.900] zwei", "[10:00:05.000] already english"});
        speech("2026-03-01-stream-english.txt",
               {"[10:00:00.900] two english", "[10:00:05.000] already english", "[10:00:00.100] one english"});
        QCOMPARE(find("english"), QStringList({"*eins|one english", "*zwei|two english", "*already english|"}));
        QCOMPARE(find("zwei"), QStringList({"*zwei|two english"}));
        // Each text on its own has every word
        QCOMPARE(find("zwei english"), QStringList());
        // In both the original and the translation, but still one result
        QCOMPARE(find("already").size(), 1);
    }
    void translatedChatIsJoinedWithTheRawLog() {
        const QDateTime time(QDate(2026, 3, 1), QTime(10, 0));
        chat("2026-03-01.txt", {"[10:00:00] Anna: hola", "[10:00:00] Bob: hola", "[10:00:09] Anna: adios"});
        write(paths().raw + "/twitch/alpha/2026-03-01.txt", {
            rawLine("r1", "Anna", "hola", time.addMSecs(700)), rawLine("r2", "Bob", "hola", time.addMSecs(800)),
            rawLine("r3", "Anna", "adios", time.addSecs(9))});
        // Older messages can be translated later
        chat("2026-03-01-english.txt", {"[10:00:09] Anna: bye", "[10:00:00] Bob: hello bob", "[10:00:00] Anna: hello anna"});
        const auto result = search("hello");
        QCOMPARE(shown(result.entries), QStringList({"hola|hello anna", "hola|hello bob"}));
        QCOMPARE(result.entries.first().message.id(), QString("r1"));
        QVERIFY(result.entries.first().fromRawLog);
        QCOMPARE(find("bye from:anna"), QStringList({"adios|bye"}));
        QCOMPARE(find("hello from:anna"), QStringList({"hola|hello anna"}));
        QCOMPARE(find("from:bob"), QStringList({"hola|hello bob"}));
        QCOMPARE(find("bye type:speech"), QStringList());
    }
    void severalMessagesInTheSameSecond() {
        chat("2026-03-01.txt", {"[10:00:00] Bot: uno", "[10:00:00] Bot: dos"});
        chat("2026-03-01-english.txt", {"[10:00:00] Bot: one", "[10:00:00] Bot: two"});
        QCOMPARE(find("two"), QStringList({"dos|two"}));
        QCOMPARE(find("from:bot"), QStringList({"uno|one", "dos|two"}));
    }
    void severalLanguages() {
        chat("2026-03-01.txt", {"[10:00:00] Anna: hola"});
        chat("2026-03-01-english.txt", {"[10:00:00] Anna: hello"});
        chat("2026-03-01-german.txt", {"[10:00:00] Anna: hallo"});
        QCOMPARE(find("hallo"), QStringList({"hola|hallo"}));  // Shows what was found
        QCOMPARE(find("hello"), QStringList({"hola|hello"}));
        QCOMPARE(find("h").size(), 1);
    }
    void aTranslationWithoutItsOriginalIsStillFound() {
        chat("2026-03-01-english.txt", {"[10:00:00] Anna: hello"});
        const auto result = search("hello");
        QCOMPARE(shown(result.entries), QStringList({"|hello"}));
        QCOMPARE(result.entries.first().message.user().shownName(), QString("Anna"));
    }
    void findsTheOriginalsInLargeFiles() {
        QStringList originals, translations;
        for (int i = 0; i < 20000; ++i) {
            const QString time = QTime(8, 0).addMSecs(i * 1500).toString("HH:mm:ss.zzz");
            originals.append(QString("[%1] frase %2").arg(time).arg(i));
            translations.prepend(QString("[%1] phrase %2%3").arg(time).arg(i).arg(i % 2000 ? "" : " needle"));
        }
        speech("2026-03-01-stream.txt", originals);
        speech("2026-03-01-stream-english.txt", translations);
        QStringList expected;
        for (int i = 0; i < 20000; i += 2000) expected.append(QString("*frase %1|phrase %1 needle").arg(i));
        QCOMPARE(find("needle"), expected);

        // Of too many the newest, though they come first in this file
        const auto newest = search("phrase", 2);
        QVERIFY(newest.limited);
        QCOMPARE(shown(newest.entries), QStringList({"*frase 19998|phrase 19998", "*frase 19999|phrase 19999"}));
    }
    void contextHasBothKindsWithTranslations() {
        QStringList lines;  // A busy chat, with two messages a second
        for (int i = 0; i < 400; ++i)
            lines.append(QString("[%1] Anna: chat %2").arg(QTime(10, 0).addSecs(i / 2).toString("HH:mm:ss")).arg(i));
        chat("2026-03-01.txt", lines);
        chat("2026-03-01-english.txt", {"[10:01:40] Anna: translated"});
        speech("2026-03-01-stream.txt", {"[09:50:00.000] long ago", "[10:01:30.100] uno", "[10:01:38.200] dos",
                                         "[10:01:44.300] tres", "[10:30:00.000] much later"});
        speech("2026-03-01-stream-english.txt", {"[10:01:38.200] two"});

        const auto around = [&](const QString& input) {
            const auto found = search(input);
            return findLogContext(found.entries.first(), 2, paths(), {});
        };
        const auto chatContext = around("\"chat 199\"");
        QCOMPARE(shown(chatContext.before), QStringList({"*uno|", "chat 197|", "*dos|two", "chat 198|"}));
        QCOMPARE(shown(chatContext.after), QStringList({"chat 200|translated", "chat 201|", "*tres|"}));
        const auto speechContext = around("tres");
        QCOMPARE(shown(speechContext.before), QStringList({"*uno|", "*dos|two", "chat 208|", "chat 209|"}));
        // Speech further on is kept, as the next thing that was said
        QCOMPARE(shown(speechContext.after), QStringList({"chat 210|", "chat 211|", "*much later|"}));
    }
};
QTEST_GUILESS_MAIN(TestLogTranslations)
#include "test_log_translations.moc"
