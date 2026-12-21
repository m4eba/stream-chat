#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QDirIterator>
#include "services/chat_logger.h"
#include "services/settings_manager.h"

class TestChatLogger : public QObject {
    Q_OBJECT
private slots:
    void writesOneLineAndDeduplicates() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* settings = SettingsManager::instance();
        settings->setEnableChatLogging(true);
        settings->setChatLogPath(directory.path());
        ChatMessage message("log-regression", "668", ChatUser("1", "user", "User", PlatformType::Kick),
                            "hello\nforged\rline", PlatformType::Kick);
        auto* logger = ChatLogger::instance();
        logger->logMessage(PlatformType::Kick, "example", message);
        logger->logMessage(PlatformType::Kick, "example", message);
        logger->flushAll();
        QFile file(directory.path() + "/kick/example/" + QDate::currentDate().toString("yyyy-MM-dd") + ".txt");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto content = file.readAll();
        QCOMPARE(content.count('\n'), 1);
        QVERIFY(content.contains("hello forged line"));
        settings->setEnableChatLogging(false);
    }
    void usesTheDayOfTheMessage() {
        QTemporaryDir directory;
        auto* settings = SettingsManager::instance();
        settings->setEnableChatLogging(true);
        settings->setChatLogPath(directory.path());
        ChatMessage message("late", "668", ChatUser("1", "user", "User", PlatformType::Kick), "hello", PlatformType::Kick);
        const QDate yesterday = QDate::currentDate().addDays(-1);
        message.setTimestamp(QDateTime(yesterday, QTime(23, 59, 59)));  // Arrived after midnight
        ChatLogger::instance()->logMessage(PlatformType::Kick, "example", message);
        QFile file(directory.path() + "/kick/example/" + yesterday.toString("yyyy-MM-dd") + ".txt");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("[23:59:59] User: hello\n"));
        settings->setEnableChatLogging(false);
    }
    void captionsAndTranslationsHaveTheirOwnLogs() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* settings = SettingsManager::instance();
        auto* logger = ChatLogger::instance();
        const QDateTime time(QDate::currentDate(), QTime(12, 30, 5, 320));
        const QString base = directory.path() + "/twitch/example/" + QDate::currentDate().toString("yyyy-MM-dd");
        settings->setTranscriptLogPath(directory.path());
        settings->setEnableTranscriptLogging(false);
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, {}, "Hola");
        QVERIFY(!QFile::exists(base + "-stream.txt"));

        settings->setEnableTranscriptLogging(true);
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, {}, "Hola a\ntodos");
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, "English", "Hello everyone");
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, "../Brazilian Portuguese", "Olá");
        ChatMessage message("1", "668", ChatUser("1", "user", "User", PlatformType::Twitch), "Buenas",
                            PlatformType::Twitch);
        settings->setEnableTranscriptLogging(false);

        const QString chat = directory.path() + "/chat/twitch/example/" + QDate::currentDate().toString("yyyy-MM-dd");
        settings->setChatLogPath(directory.path() + "/chat");
        settings->setEnableChatLogging(false);
        logger->logChatTranslation(PlatformType::Twitch, "Example", message, "English", "Good evening");
        QVERIFY(!QFile::exists(chat + "-english.txt"));
        settings->setEnableChatLogging(true);
        logger->logMessage(PlatformType::Twitch, "Example", message);
        logger->logChatTranslation(PlatformType::Twitch, "Example", message, "English", "Good evening");
        settings->setEnableChatLogging(false);

        const auto read = [](const QString& path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        QCOMPARE(read(base + "-stream.txt"), QString("[12:30:05.320] Hola a todos\n"));
        QCOMPARE(read(base + "-stream-english.txt"), QString("[12:30:05.320] Hello everyone\n"));
        QCOMPARE(read(base + "-stream--brazilian-portuguese.txt"), QString("[12:30:05.320] Olá\n"));
        const QString original = read(chat + ".txt");
        QVERIFY(original.endsWith("] User: Buenas\n"));
        QCOMPARE(read(chat + "-english.txt"), QString(original).replace("Buenas", "Good evening"));
    }
    void linesWrittenAfterMidnightBelongToTheirDay() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* settings = SettingsManager::instance();
        auto* logger = ChatLogger::instance();
        const QDateTime time(QDate::currentDate().addDays(-1), QTime(23, 59, 58));
        settings->setTranscriptLogPath(directory.path());
        settings->setChatLogPath(directory.path());
        settings->setEnableTranscriptLogging(true);
        settings->setEnableChatLogging(true);
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, {}, "Hola");
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, "English", "Hello");
        ChatMessage message("midnight", "668", ChatUser("1", "user", "User", PlatformType::Twitch), "Buenas",
                            PlatformType::Twitch);
        message.setTimestamp(time.toUTC());
        logger->logMessage(PlatformType::Twitch, "Example", message);
        logger->logChatTranslation(PlatformType::Twitch, "Example", message, "English", "Good evening");
        settings->setEnableTranscriptLogging(false);
        settings->setEnableChatLogging(false);

        const QString day = time.date().toString("yyyy-MM-dd");
        QCOMPARE(QDir(directory.path() + "/twitch/example").entryList(QDir::Files, QDir::Name),
                 QStringList({day + "-english.txt", day + "-stream-english.txt", day + "-stream.txt", day + ".txt"}));
    }
    void preventsPathTraversal() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* settings = SettingsManager::instance();
        settings->setEnableRawLogging(true);
        settings->setRawLogPath(directory.path() + "/logs");
        ChatLogger::instance()->logRaw(PlatformType::Kick, "../../escaped", "test-frame");
        QVERIFY(!QDir(directory.path() + "/escaped").exists());
        settings->setEnableRawLogging(false);
    }
};
QTEST_MAIN(TestChatLogger)
#include "test_chat_logger.moc"
