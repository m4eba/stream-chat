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
    void captionsAndTranslationsHaveTheirOwnLogs() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* settings = SettingsManager::instance();
        auto* logger = ChatLogger::instance();
        const QDateTime time(QDate::currentDate(), QTime(12, 30, 5));
        const QString base = directory.path() + "/twitch/example/" + QDate::currentDate().toString("yyyy-MM-dd");
        settings->setTranscriptLogPath(directory.path());
        settings->setEnableTranscriptLogging(false);
        logger->logCaption(PlatformType::Twitch, "Example", time, "Hola");
        QVERIFY(!QFile::exists(base + "-stream.txt"));

        settings->setEnableTranscriptLogging(true);
        logger->logCaption(PlatformType::Twitch, "Example", time, "Hola a\ntodos");
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, "Hello everyone");
        ChatMessage message("1", "668", ChatUser("1", "user", "User", PlatformType::Twitch), "Buenas",
                            PlatformType::Twitch);
        logger->logChatTranslation(PlatformType::Twitch, "Example", message, "Good evening");
        settings->setEnableTranscriptLogging(false);

        QFile stream(base + "-stream.txt");
        QVERIFY(stream.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(stream.readAll()), QString("[12:30:05] Hola a todos\n[12:30:05] → Hello everyone\n"));
        QFile chat(base + "-chat.txt");
        QVERIFY(chat.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(chat.readAll()).split('\n');
        QVERIFY(lines[0].contains("User") && lines[0].contains("Buenas"));
        QVERIFY(lines[1].endsWith("→ Good evening"));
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
        logger->logCaption(PlatformType::Twitch, "Example", time, "Hola");
        logger->logCaptionTranslation(PlatformType::Twitch, "Example", time, "Hello");
        ChatMessage message("midnight", "668", ChatUser("1", "user", "User", PlatformType::Twitch), "Buenas",
                            PlatformType::Twitch);
        message.setTimestamp(time.toUTC());
        logger->logMessage(PlatformType::Twitch, "Example", message);
        logger->logChatTranslation(PlatformType::Twitch, "Example", message, "Good evening");
        settings->setEnableTranscriptLogging(false);
        settings->setEnableChatLogging(false);

        const QString day = time.date().toString("yyyy-MM-dd");
        QCOMPARE(QDir(directory.path() + "/twitch/example").entryList(QDir::Files, QDir::Name),
                 QStringList({day + "-chat.txt", day + "-stream.txt", day + ".txt"}));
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
