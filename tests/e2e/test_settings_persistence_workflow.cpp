#include <QtTest>
#include <QComboBox>
#include <QSpinBox>
#include "helpers/desktop_test_harness.h"
#include "services/settings_manager.h"
#include "ui/settings_dialog.h"

class TestSettingsPersistenceWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); SettingsManager::instance()->setChatFontSize(12); }
    void applyChangesThroughTheActualDialog() {
        SettingsDialog dialog(app->window());
        dialog.show();
        auto* font = dialog.findChild<QComboBox*>("chatFontSize");
        auto* history = dialog.findChild<QSpinBox*>("messageHistoryLimit");
        QVERIFY(font && history);
        font->setCurrentIndex(font->findData(16));
        history->setValue(700);
        QSignalSpy changed(SettingsManager::instance(), &SettingsManager::settingsChanged);
        QTest::mouseClick(DesktopTestHarness::button(&dialog, "Apply"), Qt::LeftButton);
        QCOMPARE(SettingsManager::instance()->chatFontSize(), 16);
        QCOMPARE(SettingsManager::instance()->messageHistoryLimit(), 700);
        QVERIFY(changed.count() > 0);
        SettingsDialog reopened;
        QCOMPARE(reopened.findChild<QComboBox*>("chatFontSize")->currentData().toInt(), 16);
        QCOMPARE(reopened.findChild<QSpinBox*>("messageHistoryLimit")->value(), 700);
    }
    void cancelDoesNotPersistControlEdits() {
        const int before = SettingsManager::instance()->chatFontSize();
        SettingsDialog dialog(app->window());
        dialog.show();
        auto* font = dialog.findChild<QComboBox*>("chatFontSize");
        QVERIFY(font);
        font->setCurrentIndex(font->findData(14));
        QTest::mouseClick(DesktopTestHarness::button(&dialog, "Cancel"), Qt::LeftButton);
        QCOMPARE(SettingsManager::instance()->chatFontSize(), before);
        SettingsDialog reopened;
        QCOMPARE(reopened.findChild<QComboBox*>("chatFontSize")->currentData().toInt(), before);
    }
    void settingsSurviveASeparateProcess() {
        QTemporaryDir root;
        QVERIFY(!DesktopTestHarness::persistedSession(root.path(), "seed").isEmpty());
        const auto restored = DesktopTestHarness::persistedSession(root.path(), "inspect");
        QVERIFY(!restored.isEmpty());
        QCOMPARE(restored["fontSize"].toInt(), 16);
        QCOMPARE(restored["historyLimit"].toInt(), 700);
    }
};
QTEST_MAIN(TestSettingsPersistenceWorkflow)
#include "test_settings_persistence_workflow.moc"
