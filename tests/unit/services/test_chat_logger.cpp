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
