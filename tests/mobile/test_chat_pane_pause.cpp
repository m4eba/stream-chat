#include <QtTest/QtTest>
#include <QAbstractItemModelTester>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "../helpers/http_test_server.h"
#include "database/channel_dao.h"
#include "database/database.h"
#include "database/message_dao.h"
#include "mobile/chat_message_model.h"
#include "mobile/message_painted_item.h"
#include "services/badge_cache.h"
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
    void drag_to_top_loads_stored_messages();
    void new_message_keeps_stored_messages();
    void stored_messages_show_after_restart();
    void deleted_and_banned_messages_are_marked();
    void long_press_opens_the_message_menu();
    void badges_appear_once_their_list_is_loaded();
    void tapping_selects_the_chat();
    void write_button_is_only_there_when_wanted();
    void hidden_header_leaves_only_the_marker();
    void resizing_keeps_the_newest_message_in_view();
    void resizing_keeps_the_place_when_paused();

private:
    static constexpr int LIMIT = 100;

    void addMessages(int count);
    void dragUp();
    void storeMessages(int count);
    QVariant role(int row, const char* name) const;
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
    QVERIFY(Database::instance()->initialize(m_settingsDir.filePath("test.db")));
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
    QList<QQuickItem*> items = content->childItems();
    for (qsizetype i = 0; i < items.size(); i++) {
        items.append(items[i]->childItems());
        auto* item = qobject_cast<MessagePaintedItem*>(items[i]);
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

void TestChatPanePause::storeMessages(int count)
{
    ChannelRecord record;
    record.platform = m_key.platform;
    record.channelId = m_key.channelId;
    record.name = m_key.channelId;
    const int channel = ChannelDao().insertChannel(record);
    QVERIFY(channel > 0);

    QList<ChatMessage> messages;
    for (int i = 0; i < count; i++) {
        messages.append(ChatMessage(QString("stored-%1").arg(i), m_key.channelId,
                                    ChatUser("1", "user", "User", m_key.platform), "old message", m_key.platform));
        messages.last().setTimestamp(QDateTime::currentDateTime().addDays(-1));
    }
    // The database holds what the chat shows as well
    QVERIFY(MessageDao().insertMessages(channel, messages + ChatConnectionManager::instance()->messages(m_key)));
}

QVariant TestChatPanePause::role(int row, const char* name) const
{
    return m_model->data(m_model->index(row), m_model->roleNames().key(name));
}

void TestChatPanePause::drag_to_top_loads_stored_messages()
{
    storeMessages(150);
    dragUp();
    QMetaObject::invokeMethod(m_list, "positionViewAtBeginning");
    dragUp();
    QCOMPARE(m_model->count(), LIMIT + 100);
    QCOMPARE(role(0, "messageId").toString(), QString("stored-50"));
    QVERIFY(!role(0, "timeHeader").toString().isEmpty());
    QVERIFY(role(1, "timeHeader").toString().isEmpty());
    QVERIFY(!role(100, "timeHeader").toString().isEmpty());
    QVERIFY(paused());

    // What was on top before is still there, with the older messages above it
    const QString first = role(100, "messageId").toString();
    const auto visible = visibleMessages();
    QVERIFY2(visible.contains(first), qPrintable(QStringList(visible.keys()).join(", ")));

    QCOMPARE(m_model->loadMoreHistory(), 50);
    QCOMPARE(m_model->loadMoreHistory(), 0);
}

void TestChatPanePause::new_message_keeps_stored_messages()
{
    ChatConnectionManager::instance()->clearMessages(m_key);
    emit ChatTabManager::instance()->messagesUpdated(m_key);
    storeMessages(5);
    QCOMPARE(m_model->loadMoreHistory(), 5);  // As after a restart, before any chat arrived
    addMessages(2);
    QCOMPARE(m_model->count(), 7);
    QCOMPARE(role(0, "messageId").toString(), QString("stored-0"));
}

void TestChatPanePause::stored_messages_show_after_restart()
{
    storeMessages(5);
    ChatConnectionManager::instance()->clearMessages(m_key);
    ChatMessageModel model;
    model.setConnectionKey(m_key.toString());
    QCOMPARE(model.count(), 100);  // The newest ones
    QCOMPARE(model.data(model.index(99), ChatMessageModel::IdRole).toString(), QString("id-%1").arg(m_sent - 1));
}

void TestChatPanePause::deleted_and_banned_messages_are_marked()
{
    const int last = m_model->count() - 1;
    emit ChatTabManager::instance()->eventReceived(m_key, ChatEventPtr(
        new MessageDeletedEvent(m_key.channelId, m_key.platform, role(last, "messageId").toString())));
    QVERIFY(role(last, "isDeleted").toBool());
    QVERIFY(!role(last - 1, "isDeleted").toBool());

    emit ChatTabManager::instance()->eventReceived(m_key, ChatEventPtr(
        new TimeoutEvent(m_key.channelId, m_key.platform, "1", "user", 60)));
    QVERIFY(role(0, "isDeleted").toBool());
    // Reloading emotes copies the messages again
    emit ChatTabManager::instance()->messagesUpdated(m_key);
    QVERIFY(role(0, "isDeleted").toBool());
}

void TestChatPanePause::long_press_opens_the_message_menu()
{
    const QPoint pos(150, 200);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, pos);
    QTest::qWait(1000);
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, pos);

    QObject* menu = nullptr;
    for (auto* object : m_view->rootObject()->findChildren<QObject*>()) {
        if (object->metaObject()->indexOfProperty("messageText") >= 0) menu = object;
    }
    QVERIFY(menu);
    QVERIFY(menu->property("opened").toBool());
    QVERIFY(menu->property("messageText").toString().startsWith("message "));
}

void TestChatPanePause::badges_appear_once_their_list_is_loaded()
{
    ChatUser user("1", "user", "User", m_key.platform);
    user.setBadges({{"subscriber/3", "subscriber", {}, {}}});
    const ChatMessage message("with-badge", m_key.channelId, user, "hello", m_key.platform);
    ChatConnectionManager::instance()->appendMessage(m_key, message);
    emit ChatTabManager::instance()->messageReceived(m_key, message);
    QTest::qWait(200);

    const auto shownBadge = [this]() {
        const auto* content = m_list->property("contentItem").value<QQuickItem*>();
        QList<QQuickItem*> items = content->childItems();
        for (qsizetype i = 0; i < items.size(); i++) {
            items.append(items[i]->childItems());
            const auto* item = qobject_cast<MessagePaintedItem*>(items[i]);
            if (!item) continue;
            const auto shown = item->message().value<ChatMessage>();
            if (shown.id() == "with-badge") return shown.user().badges().value(0);
        }
        return UserBadge{};
    };
    QCOMPARE(shownBadge().id, QString("subscriber/3"));
    QVERIFY(shownBadge().imageUrl.isEmpty());

    HttpTestServer proxy;
    const QUrl image = proxy.url().resolved(QUrl("badge.png"));
    proxy.responseBody = "{\"subscriber/3\": \"" + image.toEncoded() + "\"}";
    qputenv("STREAMCHAT_PROXY_URL", proxy.url().toEncoded());
    BadgeCache::instance()->loadChannelBadges(m_key.channelId);
    QTRY_COMPARE(shownBadge().imageUrl, image);
    qunsetenv("STREAMCHAT_PROXY_URL");
}

void TestChatPanePause::tapping_selects_the_chat()
{
    QSignalSpy selected(m_view->rootObject(), SIGNAL(selected()));
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, {150, 250});
    QCOMPARE(selected.size(), 1);
    QVERIFY(!paused());
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, {50, 16});
    QCOMPARE(selected.size(), 2);

    dragUp();
    QCOMPARE(selected.size(), 2);

    m_view->rootObject()->setProperty("connectionKey", "2:empty:0");
    QTRY_COMPARE(m_model->rowCount(), 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, {150, 400});
    QCOMPARE(selected.size(), 3);
}

void TestChatPanePause::write_button_is_only_there_when_wanted()
{
    QSignalSpy selected(m_view->rootObject(), SIGNAL(selected()));
    QSignalSpy write(m_view->rootObject(), SIGNAL(writeRequested()));
    const QPoint button(360 - 4 - 28 - 8 - 14, 16);  // Left of the close button
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, button);
    QCOMPARE(write.size(), 0);
    QCOMPARE(selected.size(), 1);

    m_view->rootObject()->setProperty("showWriteButton", true);
    QTest::qWait(50);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, button);
    QCOMPARE(write.size(), 1);
    QCOMPARE(selected.size(), 1);
}

void TestChatPanePause::hidden_header_leaves_only_the_marker()
{
    auto* pane = m_view->rootObject();
    const double listY = m_list->y();
    pane->setProperty("showHeader", false);
    QTRY_COMPARE(m_list->y(), listY - 32);
    pane->setProperty("marked", true);
    QTRY_COMPARE(m_list->y(), listY - 30);
    QTRY_VERIFY(m_list->property("atYEnd").toBool());  // Still at the newest message
}

void TestChatPanePause::resizing_keeps_the_newest_message_in_view()
{
    const QString newest = QString("id-%1").arg(m_sent - 1);
    for (const QSize size : {QSize(700, 200), QSize(360, 500), QSize(250, 200), QSize(360, 500)}) {
        m_view->resize(size);
        QTRY_COMPARE(m_view->rootObject()->size().toSize(), size);
        QTest::qWait(200);
        QVERIFY(!paused());
        QVERIFY2(visibleMessages().contains(newest), qPrintable(QString("%1x%2").arg(size.width()).arg(size.height())));
        QVERIFY(m_list->property("atYEnd").toBool());
    }
}

void TestChatPanePause::resizing_keeps_the_place_when_paused()
{
    dragUp();
    dragUp();
    QVERIFY(paused());
    const auto before = visibleMessages();
    m_view->resize(700, 200);
    QTest::qWait(300);
    QVERIFY(paused());
    const auto after = visibleMessages();
    QVERIFY(std::any_of(after.keyBegin(), after.keyEnd(), [&](const QString& id) { return before.contains(id); }));
}

QTEST_MAIN(TestChatPanePause)
#include "test_chat_pane_pause.moc"
