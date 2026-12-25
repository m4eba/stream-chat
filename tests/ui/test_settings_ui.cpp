#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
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
    void labelsAreAlignedWithTheirFields() {
        SettingsDialog dialog(app->window());
        dialog.show();
        auto* tabs = dialog.findChild<QTabWidget*>();
        int compared = 0;
        for (int tab = 0; tab < tabs->count(); ++tab) {
            tabs->setCurrentIndex(tab);
            QCoreApplication::processEvents();
            for (auto* form : tabs->widget(tab)->findChildren<QFormLayout*>()) {
                for (int row = 0; row < form->rowCount(); ++row) {
                    const auto* label = form->itemAt(row, QFormLayout::LabelRole);
                    auto* field = form->itemAt(row, QFormLayout::FieldRole)->widget();
                    if (!label || !(qobject_cast<QComboBox*>(field) || qobject_cast<QAbstractSpinBox*>(field))) continue;
                    QVERIFY2(qAbs(label->geometry().center().y() - field->geometry().center().y()) <= 1,
                             qPrintable(qobject_cast<QLabel*>(label->widget())->text()));
                    ++compared;
                }
            }
        }
        QVERIFY(compared > 10);
    }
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
    void speakerColorsNeedTheGpuAndAModel() {
        SettingsDialog dialog;
        auto* gpu = dialog.findChild<QCheckBox*>("speechUsesGpu");
        auto* speakers = dialog.findChild<QCheckBox*>("speakerColors");
        auto* download = dialog.findChild<QWidget*>("speakersDownload");
        QVERIFY(gpu && speakers && download);
        QVERIFY(gpu->isChecked() && !speakers->isChecked() && download->isHidden());
        speakers->setChecked(true);
        QVERIFY(!download->isHidden());
        gpu->setChecked(false);
        QVERIFY(!speakers->isEnabled() && download->isHidden());
        gpu->setChecked(true);
        QTest::mouseClick(DesktopTestHarness::button(&dialog, "Apply"), Qt::LeftButton);
        QVERIFY(SettingsManager::instance()->speakerColors());
        SettingsManager::instance()->setSpeakerColors(false);
    }
    void theChatHeaderOptionsAreStored() {
        auto* settings = SettingsManager::instance();
        QCOMPARE(settings->paneAccountIcon(), PaneAccountIcon::CombinedTabs);
        QVERIFY(settings->showPaneLiveDot() && settings->showPaneViewers());
        {
            SettingsDialog dialog;
            auto* icon = dialog.findChild<QComboBox*>("paneAccountIcon");
            icon->setCurrentIndex(icon->findData(static_cast<int>(PaneAccountIcon::Always)));
            dialog.findChild<QCheckBox*>("showPaneLiveDot")->setChecked(false);
            dialog.findChild<QCheckBox*>("showPaneViewers")->setChecked(false);
            DesktopTestHarness::button(&dialog, "Apply")->click();
        }
        QCOMPARE(settings->paneAccountIcon(), PaneAccountIcon::Always);
        QVERIFY(!settings->showPaneLiveDot() && !settings->showPaneViewers());
        SettingsDialog reopened;
        QCOMPARE(reopened.findChild<QComboBox*>("paneAccountIcon")->currentText(), QString("Always"));
        QVERIFY(!reopened.findChild<QCheckBox*>("showPaneViewers")->isChecked());
        settings->setPaneAccountIcon(PaneAccountIcon::CombinedTabs);
        settings->setShowPaneLiveDot(true);
        settings->setShowPaneViewers(true);
    }
    void theVideoBufferIsStored() {
        QCOMPARE(SettingsManager::instance()->videoBuffer(), 3);
        {
            SettingsDialog dialog;
            dialog.findChild<QSpinBox*>("videoBuffer")->setValue(8);
            DesktopTestHarness::button(&dialog, "Apply")->click();
        }
        QCOMPARE(SettingsManager::instance()->videoBuffer(), 8);
        QCOMPARE(SettingsDialog().findChild<QSpinBox*>("videoBuffer")->value(), 8);
        SettingsManager::instance()->setVideoBuffer(3);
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
