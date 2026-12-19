#include <QtTest>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "services/sync_manager.h"
#include "ui/settings_dialog.h"
#include "ui/sync_code_widget.h"

class TestPhoneSync : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static AccountRecord account() {
        AccountRecord record;
        record.platform = PlatformType::Twitch;
        record.userId = "sync-user";
        record.username = "syncuser";
        record.displayName = "SyncUser";
        record.accessToken = "access";
        record.refreshToken = "refresh";
        record.expiresAt = QDateTime::currentDateTime().addDays(1);
        return record;
    }
    static void removeAccount() {
        for (const auto& saved : AccountManager::instance()->getAllAccounts()) {
            if (saved.userId == "sync-user") AccountManager::instance()->deleteAccount(saved.id);
        }
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }

    void codesAreOnlyThereWhileThePageIsOpen() {
        for (int i = 0; i < 40; ++i) {
            const QString name = QUuid::createUuid().toString(QUuid::Id128);
            ChannelStore::instance()->addChannel(ChannelKey(PlatformType::Kick, QString::number(i + 1)), name, name);
        }
        QVERIFY(splitIntoSyncCodes(SyncManager::instance()->createPayload(false).toData()).size() > 1);
        SettingsDialog dialog;
        dialog.show();
        auto* tabs = dialog.findChild<QTabWidget*>();
        auto* page = dialog.findChild<SyncCodeWidget*>();
        QVERIFY(tabs && page);
        tabs->setCurrentWidget(page);
        auto* code = page->findChild<QLabel*>("syncCode");
        auto* toggle = page->findChild<QPushButton*>("syncToggle");
        QVERIFY(code->pixmap().isNull());

        QTest::mouseClick(toggle, Qt::LeftButton);
        QVERIFY(!code->pixmap().isNull());
        // A code that is cut off or covered cannot be scanned, however small the window
        dialog.resize(dialog.minimumSize());
        QTest::qWait(200);
        QVERIFY(page->rect().contains(code->geometry()));
        QVERIFY(!code->geometry().intersects(page->findChild<QLabel*>("syncStatus")->geometry()));
        QTest::mouseClick(toggle, Qt::LeftButton);
        QVERIFY(code->pixmap().isNull());

        QTest::mouseClick(toggle, Qt::LeftButton);
        tabs->setCurrentIndex(0);
        QVERIFY(code->pixmap().isNull());
    }

    void loginsAreLeftOutUnlessChosen() {
        QVERIFY(AccountManager::instance()->saveAccount(account()));
        SyncCodeWidget page;
        page.show();
        auto* accounts = page.findChild<QCheckBox*>("syncAccounts");
        QVERIFY(accounts->isEnabled());
        QVERIFY(!accounts->isChecked());
        QVERIFY(SyncManager::instance()->createPayload(false).accounts.isEmpty());
        QCOMPARE(SyncManager::instance()->createPayload(true).accounts.size(), 1);
        removeAccount();
    }

    void importsWhatIsMissing() {
        SyncPayload payload;
        payload.expiresAt = QDateTime::currentDateTime().addSecs(60);
        payload.accounts.append({PlatformType::Twitch, "sync-user", "syncuser", "SyncUser", "access", "refresh",
                                 QDateTime::currentDateTime().addDays(1)});
        payload.channels.append({PlatformType::Twitch, "4242", "other", "Other", QUrl("https://example.com/a.png"), true});

        auto* sync = SyncManager::instance();
        QSignalSpy completed(sync, &SyncManager::importCompleted);
        sync->importData(payload.toData());
        QCOMPARE(completed.takeFirst(), (QVariantList{1, 1}));
        QCOMPARE(AccountManager::instance()->getActiveAccount(PlatformType::Twitch).userId, "sync-user");
        const auto* channel = ChannelStore::instance()->channel(ChannelKey(PlatformType::Twitch, "4242"));
        QVERIFY(channel && channel->isFavorite);
        QCOMPARE(channel->profileImageUrl, QUrl("https://example.com/a.png"));

        payload.accounts.first().accessToken = "newer";
        sync->importData(payload.toData());
        QCOMPARE(completed.takeFirst(), (QVariantList{0, 0}));
        QCOMPARE(AccountManager::instance()->getActiveAccount(PlatformType::Twitch).accessToken, "newer");
        removeAccount();
    }

    void refusesExpiredCodes() {
        SyncPayload payload;
        payload.expiresAt = QDateTime::currentDateTime().addSecs(-1);
        QSignalSpy failed(SyncManager::instance(), &SyncManager::importFailed);
        SyncManager::instance()->importData(payload.toData());
        QCOMPARE(failed.count(), 1);
        QVERIFY(failed.first().first().toString().contains("expired"));
    }
};
QTEST_MAIN(TestPhoneSync)
#include "test_phone_sync.moc"
