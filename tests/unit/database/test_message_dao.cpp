#include <QtTest/QtTest>
#include "database/channel_dao.h"
#include "database/message_dao.h"
#include "helpers/database_test_helper.h"

class TestMessageDao : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
    int channelId = 0;
private slots:
    void init() {
        database.initialize();
        database.reset();
        ChannelRecord channel;
        channel.platform = PlatformType::Kick;
        channel.channelId = "5000000000";
        channel.name = "example";
        channelId = ChannelDao().insertChannel(channel);
        QVERIFY(channelId > 0);
    }
    void cleanup() { database.cleanup(); }
    void preservesContextAndTypes_data() {
        QTest::addColumn<int>("type");
        for (int i = 0; i <= static_cast<int>(MessageType::Announcement); ++i)
            QTest::newRow(qPrintable(QString::number(i))) << i;
    }
    void preservesContextAndTypes() {
        QFETCH(int, type);
        ChatMessage message("message", "5000000000", ChatUser("55", "user", "User", PlatformType::Kick),
                            "hello", PlatformType::Kick);
        message.setMessageType(static_cast<MessageType>(type));
        message.setDeleted(true);
        message.setTimestamp(QDateTime::fromSecsSinceEpoch(1700000000));
        MessageDao dao;
        QVERIFY(dao.insertMessage(channelId, message));
        for (const auto& messages : {dao.getMessagesForChannel(channelId), dao.searchMessages(channelId, "hello")}) {
            QCOMPARE(messages.size(), 1);
            const auto restored = messages.first();
            QCOMPARE(restored.platform(), PlatformType::Kick);
            QCOMPARE(restored.user().platform(), PlatformType::Kick);
            QCOMPARE(restored.channelId(), QString("5000000000"));
            QCOMPARE(restored.messageType(), message.messageType());
            QCOMPARE(restored.timestamp(), message.timestamp());
            QVERIFY(restored.isDeleted());
        }
    }
    void restoresAppearance() {
        ChatUser user("1", "user", "User", PlatformType::Kick);
        user.setColor(QColor("#12ab34"));
        UserBadge badge;
        badge.id = "subscriber";
        badge.name = "Subscriber";
        badge.imageUrl = QUrl("https://example.test/badge.png");
        user.addBadge(badge);
        ChatMessage message("message", "5000000000", user, "hello Kappa", PlatformType::Kick);
        message.setNativeEmotes({{"25", 6, 10}});
        MessageDao dao;
        QVERIFY(dao.insertMessage(channelId, message));

        const auto restored = dao.getMessagesForChannel(channelId).value(0);
        QCOMPARE(restored.user().color(), user.color());
        QCOMPARE(restored.user().badges().size(), 1);
        QCOMPARE(restored.user().badges().first().id, badge.id);
        QCOMPARE(restored.user().badges().first().imageUrl, badge.imageUrl);
        QCOMPARE(restored.nativeEmotes().size(), 1);
        QCOMPARE(restored.nativeEmotes().first().emoteId, QString("25"));
        QCOMPARE(restored.nativeEmotes().first().startPos, 6);
        QCOMPARE(restored.nativeEmotes().first().endPos, 10);
    }
    void pagesPrunesAndMarks() {
        QList<ChatMessage> messages;
        for (int i = 0; i < 6; ++i)
            messages.append(ChatMessage(QString::number(i), "5000000000",
                ChatUser(i % 2 ? "odd" : "even", "user", "User", PlatformType::Kick), "text", PlatformType::Kick));
        MessageDao dao;
        QVERIFY(dao.insertMessages(channelId, messages.mid(0, 4)));
        QVERIFY(dao.insertMessages(channelId, messages));  // The first four are known
        QCOMPARE(dao.getMessageCount(channelId), 6);

        const auto ids = [](const QList<ChatMessage>& list) {
            QStringList result;
            for (const auto& message : list) result.append(message.id());
            return result.join(",");
        };
        QCOMPARE(ids(dao.getMessagesBefore(channelId, {}, 2)), QString("4,5"));
        QCOMPARE(ids(dao.getMessagesBefore(channelId, "4", 3)), QString("1,2,3"));
        QCOMPARE(ids(dao.getMessagesBefore(channelId, "0", 3)), QString());

        QVERIFY(dao.markUserMessagesDeleted(channelId, "odd"));
        for (const auto& message : dao.getMessagesForChannel(channelId))
            QCOMPARE(message.isDeleted(), message.user().id() == "odd");

        QVERIFY(dao.pruneMessages(channelId, 6));
        QCOMPARE(dao.getMessageCount(channelId), 6);
        QVERIFY(dao.pruneMessages(channelId, 2));
        QCOMPARE(ids(dao.getMessagesForChannel(channelId)), QString("4,5"));
    }
    void stablePaginationAndLiteralSearch() {
        MessageDao dao;
        for (int i = 0; i < 4; ++i) {
            ChatMessage message(QString::number(i), "5000000000", ChatUser("1", "user", "User", PlatformType::Kick),
                                i == 2 ? "100%_match\\" : "plain", PlatformType::Kick);
            message.setTimestamp(QDateTime::fromSecsSinceEpoch(1700000000));
            QVERIFY(dao.insertMessage(channelId, message));
        }
        auto page = dao.getMessagesForChannel(channelId, 2, 1);
        QCOMPARE(page.size(), 2);
        QCOMPARE(page[0].id(), QString("1"));
        QCOMPARE(page[1].id(), QString("2"));
        QCOMPARE(dao.searchMessages(channelId, "%_match\\").size(), 1);
        QVERIFY(dao.getMessagesForChannel(channelId, 0).isEmpty());
        QVERIFY(dao.getMessagesForChannel(channelId, -1).isEmpty());
        QVERIFY(dao.getMessagesForChannel(channelId, 2, -1).isEmpty());
        QVERIFY(dao.searchMessages(channelId, "plain", 0).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestMessageDao)
#include "test_message_dao.moc"
