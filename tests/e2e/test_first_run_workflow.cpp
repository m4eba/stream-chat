#include <QtTest>
#include <QLineEdit>
#include <QTimer>
#include <QJsonArray>
#include "helpers/desktop_test_harness.h"
#include "ui/chat_input.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "ui/join_channel_dialog.h"

class TestFirstRunWorkflow : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void emptyApplicationHasNoAccountsOrChannels() {
        QVERIFY(QTest::qWaitForWindowExposed(app->window()));
        QVERIFY(QFile::exists(":/icons/play.svg"));
        QCOMPARE(app->tabs()->tabCount(), 0);
        QVERIFY(AccountManager::instance()->getAllAccounts().isEmpty());
        QCOMPARE(ChannelStore::instance()->channelCount(), 0);
        QCOMPARE(app->window()->findChildren<ChatInput*>().size(), 0);
    }
    void joiningFromTheDialogCreatesAConnectedTab() {
        bool completed = false;
        QTimer::singleShot(0, app->window(), [&]() {
            auto* dialog = app->window()->findChild<JoinChannelDialog*>();
            if (!dialog) return;
            auto* input = dialog->findChild<QLineEdit*>();
            if (!input) return;
            QTest::keyClicks(input, "alpha");
            QTest::mouseClick(DesktopTestHarness::button(dialog, "Join"), Qt::LeftButton);
            completed = true;
        });
        QVERIFY(QMetaObject::invokeMethod(app->window(), "onAddChannelClicked"));
        QVERIFY(completed);
        QTRY_COMPARE(app->tabs()->tabCount(), 1);
        QTRY_VERIFY(app->connected("alpha"));
        QVERIFY(!app->httpRequests.filter("/twitch/users/alpha").isEmpty());
        QCOMPARE(app->tabs()->tabBar()->channelForTab(app->tabs()->currentTabId()).name(), QString("alpha"));
        QCOMPARE(ChannelStore::instance()->channelCount(), 1);
    }
    void aFreshProcessStartsWithAnEmptySession() {
        QTemporaryDir root;
        const auto snapshot = DesktopTestHarness::persistedSession(root.path(), "inspect");
        QVERIFY(!snapshot.isEmpty());
        QCOMPARE(snapshot["visibleTabCount"].toInt(), 0);
        QVERIFY(snapshot["accounts"].toArray().isEmpty());
        QVERIFY(snapshot["tabs"].toArray().isEmpty());
    }
};
QTEST_MAIN(TestFirstRunWorkflow)
#include "test_first_run_workflow.moc"
