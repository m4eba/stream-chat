#include <QtTest/QtTest>
#include "core/models/connection_key.h"

class TestConnectionKey : public QObject {
    Q_OBJECT
private slots:
    void defaults() {
        ConnectionKey key;
        QCOMPARE(key.platform, PlatformType::Twitch);
        QCOMPARE(key.accountId, 0);
        QVERIFY(key.channelId.isEmpty());
    }
    void roundTrip() {
        const ConnectionKey key{PlatformType::Kick, "5000000000", 42};
        QCOMPARE(ConnectionKey::fromString(key.toString()), key);
        QHash<ConnectionKey, QString> connections;
        connections.insert(key, "kick");
        QCOMPARE(connections.value(ConnectionKey::fromString("1:5000000000:42")), "kick");
        QVERIFY(!connections.contains({PlatformType::Twitch, key.channelId, 42}));
        QVERIFY(!connections.contains({PlatformType::Kick, key.channelId, 43}));
    }
    void viewsOfVods() {
        const auto list = ConnectionKey::vodList(PlatformType::Twitch, "123");
        const auto vod = ConnectionKey::vod(PlatformType::Twitch, "123", "a1b2-c3");
        const ConnectionKey live{PlatformType::Twitch, "123", 0};
        QVERIFY(live.isLive() && !list.isLive() && !vod.isLive());
        QVERIFY(list.isVodList() && !vod.isVodList());
        QVERIFY(vod.isVod() && !list.isVod());
        QCOMPARE(vod.vodId(), "a1b2-c3");
        QVERIFY(live != list && list != vod && vod != ConnectionKey::vod(PlatformType::Twitch, "123", "other"));
        for (const auto& key : {live, list, vod}) QCOMPARE(ConnectionKey::fromString(key.toString()), key);
        QCOMPARE(live.title("xqc"), "xqc");
        QCOMPARE(list.title("xqc"), "xqc VODs");
    }
    void malformed_data() {
        QTest::addColumn<QString>("input");
        for (const auto& input : {"", "1:room", "1:room:2:extra", "x:room:2",
                                  "1:room:x", "99:room:0", "-1:room:0", "1:room:-1", "1::0", "1:room:0:vod/"})
            QTest::newRow(input) << QString(input);
    }
    void malformed() {
        QFETCH(QString, input);
        QVERIFY(ConnectionKey::fromString(input).channelId.isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestConnectionKey)
#include "test_connection_key.moc"
