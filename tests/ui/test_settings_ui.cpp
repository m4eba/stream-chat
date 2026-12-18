#include <QtTest>
#include <QComboBox>
#include <QListWidget>
#include <QSpinBox>
#include "helpers/desktop_test_harness.h"
#include "services/settings_manager.h"
#include "ui/settings_dialog.h"

class TestSettingsUI : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void controlsReflectStoredApplicationSettings() {
        auto* settings = SettingsManager::instance();
        settings->setChatFontSize(14);
        settings->setMessageHistoryLimit(700);
        SettingsDialog dialog;
        auto* font = dialog.findChild<QComboBox*>("chatFontSize");
        auto* history = dialog.findChild<QSpinBox*>("messageHistoryLimit");
        QVERIFY(font && history);
        QCOMPARE(font->currentData().toInt(), 14);
        QCOMPARE(history->value(), 700);
    }
    void applyingTheSelectedFontNotifiesApplicationViews() {
        SettingsDialog dialog;
        dialog.show();
        auto* font = dialog.findChild<QComboBox*>("chatFontSize");
        QVERIFY(font);
        QSignalSpy changed(SettingsManager::instance(), &SettingsManager::fontSizeChanged);
        font->setCurrentIndex(font->findData(16));
        QTest::mouseClick(DesktopTestHarness::button(&dialog, "Apply"), Qt::LeftButton);
        QCOMPARE(SettingsManager::instance()->chatFontSize(), 16);
        QCOMPARE(changed.count(), 1);
    }
    void theAccountListIsOnlyAsTallAsItsRows() {
        auto listHeight = [] {
            SettingsDialog dialog;
            dialog.show();
            return dialog.findChild<QListWidget*>("linkedAccounts")->height();
        };
        app->addAccount("one");
        const int single = listHeight();
        QVERIFY2(single < 60, qPrintable(QString::number(single)));
        app->addAccount("two");
        QVERIFY(listHeight() > single);
        app->clear();
    }
};
QTEST_MAIN(TestSettingsUI)
#include "test_settings_ui.moc"
