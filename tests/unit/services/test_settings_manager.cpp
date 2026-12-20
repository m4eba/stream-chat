#include <QtTest/QtTest>
#include <QTemporaryDir>
#include "services/settings_manager.h"

class TestSettingsManager : public QObject {
    Q_OBJECT
    QTemporaryDir directory;
private slots:
    void initTestCase() {
        QVERIFY(directory.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, directory.path());
    }
    void storesGeometryAndEmitsChanges() {
        auto* manager = SettingsManager::instance();
        QSignalSpy changed(manager, &SettingsManager::settingsChanged);
        manager->setWindowGeometry("test-geometry");
        QCOMPARE(manager->windowGeometry(), QByteArray("test-geometry"));
        manager->setChatFontSize(14);
        QCOMPARE(manager->chatFontSize(), 14);
        QVERIFY(changed.size() >= 1);
        QSettings persisted(QSettings::defaultFormat(), QSettings::UserScope, "StreamChat", "StreamChat");
        persisted.sync();
        QCOMPARE(persisted.value("appearance/chatFontSize").toInt(), 14);
    }
    void rejectsInvalidNumericValues() {
        auto* manager = SettingsManager::instance();
        manager->setMessageHistoryLimit(0);
        QCOMPARE(manager->messageHistoryLimit(), 1);
        manager->setMaxConcurrentConnections(-2);
        QCOMPARE(manager->maxConcurrentConnections(), 1);
        manager->setKickConnectionDelayMs(-10);
        QCOMPARE(manager->kickConnectionDelayMs(), 0);
        manager->setTwitchConnectionDelayMs(-10);
        QCOMPARE(manager->twitchConnectionDelayMs(), 0);
        manager->setChatFontSize(-1);
        QCOMPARE(manager->chatFontSize(), 1);
    }
    void chatTranslationIsStoredForEachChannel() {
        auto* manager = SettingsManager::instance();
        QSignalSpy toggled(manager, &SettingsManager::chatTranslationToggled);
        manager->setTranslatesChat(PlatformType::Twitch, "Example", true);
        QVERIFY(manager->translatesChat(PlatformType::Twitch, "example"));
        QVERIFY(!manager->translatesChat(PlatformType::Kick, "example"));
        manager->setTranslatesChat(PlatformType::Twitch, "example", false);
        QVERIFY(!manager->translatesChat(PlatformType::Twitch, "Example"));
        QCOMPARE(toggled.count(), 2);
    }
    void everyTranslationServiceHasItsOwnModelAndKey() {
        auto* manager = SettingsManager::instance();
        manager->setTranslationModel(TranslationBackend::OpenAiApi, " some-model ");
        manager->setTranslationApiKey(TranslationBackend::OpenAiApi, "key");
        QCOMPARE(manager->translationModel(TranslationBackend::OpenAiApi), QString("some-model"));
        QCOMPARE(manager->translationModel(TranslationBackend::ClaudeApi),
                 SettingsManager::suggestedTranslationModels(TranslationBackend::ClaudeApi).first());
        QVERIFY(manager->translationApiKey(TranslationBackend::ClaudeApi).isEmpty());
    }
    void guardsInvalidPersistedValues() {
        QSettings persisted(QSettings::defaultFormat(), QSettings::UserScope, "StreamChat", "StreamChat");
        persisted.setValue("chat/messageHistoryLimit", -50);
        persisted.setValue("connection/maxConcurrent", 0);
        persisted.sync();
        auto* manager = SettingsManager::instance();
        QVERIFY(manager->messageHistoryLimit() > 0);
        QVERIFY(manager->maxConcurrentConnections() > 0);
    }
};
QTEST_MAIN(TestSettingsManager)
#include "test_settings_manager.moc"
