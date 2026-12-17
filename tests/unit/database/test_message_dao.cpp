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
