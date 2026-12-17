#include <QtTest/QtTest>
#include <QAbstractItemModelTester>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "mobile/chat_message_model.h"
#include "mobile/message_painted_item.h"
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include "services/settings_manager.h"

/**
 * Drives the real ChatPane.qml: once the user drags up, the visible messages
 * must not move until they return to the bottom.
 */
class TestChatPanePause : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void follows_new_messages_by_default();
    void drag_up_pauses_at_history_limit();
    void emote_reload_keeps_position();
    void resume_button_jumps_to_bottom_and_trims();
    void cleared_chat_is_replaced();

private:
    static constexpr int LIMIT = 100;

    void addMessages(int count);
    void dragUp();
    QMap<QString, int> visibleMessages() const;
    bool paused() const { return !m_view->rootObject()->property("followingMessages").toBool(); }

    QTemporaryDir m_settingsDir;
    // YouTube has no provider, so subscribing does not touch the network
    ConnectionKey m_key;
    int m_sent = 0;
    int m_run = 0;
    std::unique_ptr<QQuickView> m_view;
    QQuickItem* m_list = nullptr;
    ChatMessageModel* m_model = nullptr;
};

void TestChatPanePause::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settingsDir.path());
    qmlRegisterType<ChatMessageModel>("StreamChat", 1, 0, "ChatMessageModel");
    qmlRegisterType<MessagePaintedItem>("StreamChat", 1, 0, "MessagePaintedItem");
    SettingsManager::instance()->setMessageHistoryLimit(LIMIT);
}

void TestChatPanePause::init()
{
    m_key = {PlatformType::YouTube, QString("channel%1").arg(m_run++), 0};
    ChatConnectionManager::instance()->subscribe(1, m_key, m_key.channelId);

    m_view = std::make_unique<QQuickView>();
    QSignalSpy warnings(m_view->engine(), &QQmlEngine::warnings);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(360, 500);
    m_view->setSource(QUrl::fromLocalFile(CHAT_PANE_QML));
    QVERIFY(m_view->rootObject());
    m_view->rootObject()->setProperty("connectionKey", m_key.toString());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));

    m_model = m_view->rootObject()->findChild<ChatMessageModel*>();
    QVERIFY(m_model);
    new QAbstractItemModelTester(m_model, QAbstractItemModelTester::FailureReportingMode::QtTest, m_model);
    m_list = nullptr;
    for (auto* item : m_view->rootObject()->findChildren<QQuickItem*>()) {
        if (item->inherits("QQuickListView")) m_list = item;
    }
    QVERIFY(m_list);

    addMessages(LIMIT);
    QCOMPARE(warnings.size(), 0);
}

void TestChatPanePause::cleanup()
{
    m_view.reset();
    ChatConnectionManager::instance()->unsubscribe(1, m_key);
}

void TestChatPanePause::addMessages(int count)
{
    for (int i = 0; i < count; i++) {
        const int n = m_sent++;
        const QString content = QString("message %1 ").arg(n) + QString("word ").repeated(n % 5 * 4);
        const ChatMessage message(QString("id-%1").arg(n), m_key.channelId,
                                  ChatUser("1", "user", "User", m_key.platform), content, m_key.platform);
        ChatConnectionManager::instance()->appendMessage(m_key, message);
        emit ChatTabManager::instance()->messageReceived(m_key, message);
    }
    QTest::qWait(200);  // Delegates lay out asynchronously, then the scroll timer fires
}

void TestChatPanePause::dragUp()
{
    QPoint pos(150, 150);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, pos);
    for (int i = 0; i < 20; i++) {
        pos.ry() += 12;
        QTest::mouseMove(m_view.get(), pos, 10);
    }
    QTest::qWait(200);  // Hold still, so releasing does not flick
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, pos);
    QTRY_VERIFY(!m_list->property("moving").toBool());
    QTest::qWait(100);
}

// Message id -> y position on screen
QMap<QString, int> TestChatPanePause::visibleMessages() const
{
    QMap<QString, int> result;
    const auto* content = m_list->property("contentItem").value<QQuickItem*>();
    for (auto* child : content->childItems()) {
        auto* item = qobject_cast<MessagePaintedItem*>(child);
        if (!item) continue;
        const qreal y = item->mapToItem(m_list, QPointF()).y();
        if (y + item->height() > 0 && y < m_list->height()) {
            result.insert(item->message().value<ChatMessage>().id(), qRound(y));
        }
    }
    return result;
}

void TestChatPanePause::follows_new_messages_by_default()
{
    for (int i = 0; i < 3; i++) {
        addMessages(10);
        QVERIFY(!paused());
        QVERIFY(visibleMessages().contains(QString("id-%1").arg(m_sent - 1)));
        QCOMPARE(m_model->count(), LIMIT);
    }
}

void TestChatPanePause::drag_up_pauses_at_history_limit()
{
    dragUp();
    QVERIFY(paused());
    const auto before = visibleMessages();
    QVERIFY(before.size() > 2);
    QVERIFY(!before.contains(QString("id-%1").arg(m_sent - 1)));

    for (int i = 0; i < 5; i++) {
        addMessages(50);  // More than the limit in total
        QCOMPARE(visibleMessages(), before);
    }
    QCOMPARE(m_model->newWhilePaused(), 250);
}

void TestChatPanePause::emote_reload_keeps_position()
{
    dragUp();
    addMessages(20);
    const auto before = visibleMessages();
    emit ChatTabManager::instance()->messagesUpdated(m_key);
    QTest::qWait(200);
    QCOMPARE(visibleMessages(), before);
}

void TestChatPanePause::resume_button_jumps_to_bottom_and_trims()
{
    dragUp();
    addMessages(150);
    QCOMPARE(m_model->count(), LIMIT + 150);

    const QPoint button(m_view->width() - 30, m_view->height() - 26);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, button);
    QTest::qWait(200);
    QVERIFY(!paused());
    QCOMPARE(m_model->count(), LIMIT);
    QCOMPARE(m_model->newWhilePaused(), 0);
    QVERIFY(visibleMessages().contains(QString("id-%1").arg(m_sent - 1)));

    addMessages(10);
    QVERIFY(visibleMessages().contains(QString("id-%1").arg(m_sent - 1)));
}

void TestChatPanePause::cleared_chat_is_replaced()
{
    ChatConnectionManager::instance()->clearMessages(m_key);
    addMessages(3);
    QCOMPARE(m_model->count(), 3);
}

QTEST_MAIN(TestChatPanePause)
#include "test_chat_pane_pause.moc"
