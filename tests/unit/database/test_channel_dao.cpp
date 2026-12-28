#include <QtTest/QtTest>
#include <QSqlQuery>
#include "database/channel_dao.h"
#include "database/database.h"
#include "helpers/database_test_helper.h"

class TestChannelDAO : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
private slots:
    void init() { database.initialize(); database.reset(); }
    void cleanup() { database.cleanup(); }
    void roundTripAndUpdates() {
        ChannelDao dao;
        ChannelRecord channel;
        channel.platform = PlatformType::Kick;
        channel.channelId = "668";
        channel.name = "example";
        channel.displayName = "Example";
        const int id = dao.insertChannel(channel);
        QVERIFY(id > 0);
        QCOMPARE(dao.getChannelByChannelId(PlatformType::Kick, "668").id, id);
        QVERIFY(dao.setChannelFavorite(id, true));
        QVERIFY(dao.updateLiveStatus(id, true, 123, "Game", "Title"));
        QVERIFY(dao.updateProfileImageUrl(id, QUrl("https://example.com/new.webp")));
        const auto restored = dao.getChannelById(id);
        QVERIFY(restored.isFavorite);
        QVERIFY(restored.isLive);
        QCOMPARE(restored.viewerCount, 123);
        QCOMPARE(restored.gameName, QString("Game"));
        QCOMPARE(restored.profileImageUrl, QUrl("https://example.com/new.webp"));
        QCOMPARE(dao.getFavoriteChannels().size(), 1);
        QVERIFY(dao.deleteChannel(id));
        QVERIFY(dao.getAllChannels().isEmpty());
    }
    void kickChannelsAreFoundByTheirId() {
        QSqlQuery query(Database::instance()->db());
        for (const QString name : {"668", "example"})  // The ID was once taken for a name
            QVERIFY(query.exec("INSERT INTO kick_channel_cache (channel_name, chatroom_id, channel_id, "
                               "broadcaster_user_id) VALUES ('" + name + "', '1', '668', '2')"));
        QCOMPARE(ChannelDao().kickChannelName("668"), QString("example"));
        QVERIFY(ChannelDao().kickChannelName("1").isEmpty());
    }
    void platformScopedUniqueness() {
        ChannelDao dao;
        ChannelRecord channel;
        channel.platform = PlatformType::Kick;
        channel.channelId = "123";
        channel.name = "example";
        QVERIFY(dao.insertChannel(channel) > 0);
        QVERIFY(dao.insertChannel(channel) <= 0);
        channel.platform = PlatformType::Twitch;
        QVERIFY(dao.insertChannel(channel) > 0);
        QCOMPARE(dao.getAllChannels().size(), 2);
    }
};
QTEST_GUILESS_MAIN(TestChannelDAO)
#include "test_channel_dao.moc"
