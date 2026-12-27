#include <QtTest>
#include <QListWidget>
#include <QComboBox>
#include <QMessageBox>
#include <QTimer>
#include <QJsonArray>
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "ui/settings_dialog.h"
#include "ui/join_channel_dialog.h"

class TestAccountWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void linkedAccountsAppearInSettingsAndChannelSelection() {
        const int twitch = app->addAccount("twitch-user");
        const int kick = app->addAccount("kick-user", PlatformType::Kick);
        QVERIFY(twitch > 0 && kick > 0);
        SettingsDialog settings;
        auto* accounts = settings.findChild<QListWidget*>("linkedAccounts");
        QVERIFY(accounts);
        QCOMPARE(accounts->count(), 2);
        JoinChannelDialog join;
        bool foundTwitch = false, foundKick = false;
        for (auto* combo : join.findChildren<QComboBox*>()) {
            foundTwitch |= combo->findData(twitch) >= 0;
            foundKick |= combo->findData(kick) >= 0;
        }
        QVERIFY(foundTwitch);
        QVERIFY(!foundKick);
    }
    void switchingAccountsKeepsSeparateConnectionsForTheSameChannel() {
        const int firstAccount = app->addAccount("first-user");
        const int secondAccount = app->addAccount("second-user");
        auto* accounts = AccountManager::instance();
        QVERIFY(accounts->setActiveAccount(PlatformType::Twitch, firstAccount));
        const int first = app->open("alpha", firstAccount);
        QVERIFY(accounts->setActiveAccount(PlatformType::Twitch, secondAccount));
        const int second = app->open("alpha", secondAccount);
        QVERIFY(first != second);
        QTRY_VERIFY(app->connected("alpha", firstAccount));
        QTRY_VERIFY(app->connected("alpha", secondAccount));
        const auto* a = ChatConnectionManager::instance()->getConnection({PlatformType::Twitch, "alpha", firstAccount});
        const auto* b = ChatConnectionManager::instance()->getConnection({PlatformType::Twitch, "alpha", secondAccount});
        QVERIFY(a && b && a->provider != b->provider);
        QCOMPARE(ChatTabManager::instance()->tab(first)->mainView().channel.accountId, firstAccount);
        QCOMPARE(ChatTabManager::instance()->tab(second)->mainView().channel.accountId, secondAccount);
        QCOMPARE(accounts->getActiveAccount(PlatformType::Twitch).id, secondAccount);
    }
    void settingsReauthenticateTheSelectedAccount() {
        app->addAccount("first-user");
        app->addAccount("second-user");
        SettingsDialog settings;
        settings.show();
        auto* button = DesktopTestHarness::button(&settings, "Reauthenticate...");
        QVERIFY(!button->isEnabled());
        auto* accounts = settings.findChild<QListWidget*>("linkedAccounts");
        accounts->setCurrentItem(accounts->findItems("second-user", Qt::MatchStartsWith).first());
        QVERIFY(button->isEnabled());
        bool asksForTheAccount = false;
        QTimer::singleShot(300, this, [&asksForTheAccount] {
            auto* dialog = QApplication::activeModalWidget();
            if (!dialog) return;
            for (auto* label : dialog->findChildren<QLabel*>())
                asksForTheAccount |= label->text().contains("Sign in as second-user again");
            dialog->close();
        });
        button->click();
        QVERIFY(asksForTheAccount);
    }
    void removeAnUnusedAccountThroughSettings() {
        const int id = app->addAccount("remove-user");
        SettingsDialog settings(app->window());
        settings.show();
        auto* tabs = settings.findChild<QTabWidget*>();
        QVERIFY(tabs);
        tabs->setCurrentIndex(2);
        auto* accounts = settings.findChild<QListWidget*>("linkedAccounts");
        QVERIFY(accounts);
        accounts->setCurrentRow(0);
        QTimer::singleShot(0, &settings, [&]() {
            for (auto* widget : QApplication::topLevelWidgets()) {
                if (auto* box = qobject_cast<QMessageBox*>(widget))
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
            }
        });
        auto* remove = DesktopTestHarness::button(&settings, "Remove");
        QVERIFY(remove && remove->isEnabled());
        QTest::mouseClick(remove, Qt::LeftButton);
        QCOMPARE(accounts->count(), 0);
        QCOMPARE(AccountDao().getAccountById(id).id, 0);
        QVERIFY(!AccountManager::instance()->hasActiveAccount(PlatformType::Twitch));
    }
    void accountAndActiveSelectionSurviveRestart() {
        QTemporaryDir root;
        const auto written = DesktopTestHarness::persistedSession(root.path(), "seed");
        QVERIFY(!written.isEmpty());
        const auto restored = DesktopTestHarness::persistedSession(root.path(), "inspect");
        QCOMPARE(restored["accounts"], written["accounts"]);
        const auto accounts = restored["accounts"].toArray();
        QCOMPARE(accounts.size(), 1);
        QCOMPARE(accounts.first().toObject()["username"].toString(), QString("session-user"));
        QVERIFY(accounts.first().toObject()["active"].toBool());
    }
};
QTEST_MAIN(TestAccountWorkflow)
#include "test_account_workflow.moc"
