#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include "helpers/http_test_server.h"
#include "mobile/channel_lookup.h"

class TestChannelLookup : public QObject {
    Q_OBJECT

private slots:
    void parses_names_and_addresses_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("name");
        QTest::addColumn<PlatformType>("platform");
        const auto twitch = PlatformType::Twitch;
        const auto kick = PlatformType::Kick;
        QTest::newRow("name") << " Example_1 " << "example_1" << twitch;
        QTest::newRow("at") << "@example" << "example" << twitch;
        QTest::newRow("twitch") << "https://www.twitch.tv/Example?x=1" << "example" << twitch;
        QTest::newRow("no scheme") << "m.twitch.tv/example/videos" << "example" << twitch;
        QTest::newRow("popout") << "https://www.twitch.tv/popout/example/chat" << "example" << twitch;
        QTest::newRow("kick") << "kick.com/some-one" << "some-one" << kick;
        QTest::newRow("kick popout") << "https://kick.com/popout/example/chat" << "example" << kick;
        QTest::newRow("other site") << "https://example.test/example" << "" << twitch;
        QTest::newRow("lookalike") << "https://nottwitch.tv/example" << "" << twitch;
        QTest::newRow("no channel") << "https://twitch.tv/" << "" << twitch;
        QTest::newRow("empty") << "  " << "" << twitch;
        QTest::newRow("spaces") << "two words" << "" << twitch;
    }

    void parses_names_and_addresses()
    {
        QFETCH(QString, input);
        QFETCH(QString, name);
        QFETCH(PlatformType, platform);
        const auto channel = ChannelLookup::parse(input, PlatformType::Twitch);
        QCOMPARE(channel.name, name);
        QCOMPARE(channel.platform, platform);
    }

    void finds_twitch_channel()
    {
        HttpTestServer proxy;
        qputenv("STREAMCHAT_PROXY_URL", proxy.url().toEncoded());
        proxy.responseBody = QJsonDocument(QJsonObject{
            {"id", "42"}, {"display_name", "ExAmple"}, {"profile_image_url", "https://example.test/a.png"}}).toJson();
        ChannelLookup lookup;
        QSignalSpy found(&lookup, &ChannelLookup::found);
        lookup.find("Example", PlatformType::Twitch);
        QVERIFY(found.wait());
        QVERIFY(proxy.lastRequest.startsWith("GET /twitch/users/example "));
        const auto channel = found.first().first().value<ChannelLookup::Channel>();
        QCOMPARE(channel.id, QString("42"));
        QCOMPARE(channel.name, QString("example"));
        QCOMPARE(channel.displayName, QString("ExAmple"));
        QCOMPARE(channel.profileImageUrl, QUrl("https://example.test/a.png"));
    }

    void finds_kick_channel_id()
    {
        HttpTestServer kick;
        kick.responseBody = QJsonDocument(QJsonObject{
            {"id", 668}, {"user_id", 676}, {"user", QJsonObject{{"username", "Example"}}}}).toJson();
        ChannelLookup lookup(kick.url());
        QSignalSpy found(&lookup, &ChannelLookup::found);
        lookup.find("https://kick.com/example", PlatformType::Twitch);
        QVERIFY(found.wait());
        const auto channel = found.first().first().value<ChannelLookup::Channel>();
        QCOMPARE(channel.platform, PlatformType::Kick);
        QCOMPARE(channel.id, QString("668"));
        QCOMPARE(channel.displayName, QString("Example"));
    }

    void reports_problems()
    {
        HttpTestServer server;
        ChannelLookup lookup(server.url());
        QSignalSpy failed(&lookup, &ChannelLookup::failed);
        lookup.find("two words", PlatformType::Kick);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(server.requestCount, 0);

        for (int status : {404, 500, 200}) {
            server.status = status;
            lookup.find("example", PlatformType::Kick);
            QVERIFY(failed.wait());
        }
        QCOMPARE(failed.size(), 4);
        QVERIFY(failed[1].first().toString().contains("no channel"));
        QVERIFY(failed[2].first().toString().contains("Could not reach"));
        QVERIFY(failed[3].first().toString().contains("unexpected"));
    }

    void cancel_drops_the_answer()
    {
        HttpTestServer kick;
        kick.delayMs = 50;
        ChannelLookup lookup(kick.url());
        QSignalSpy found(&lookup, &ChannelLookup::found);
        QSignalSpy failed(&lookup, &ChannelLookup::failed);
        lookup.find("example", PlatformType::Kick);
        lookup.cancel();
        QTest::qWait(200);
        QCOMPARE(found.size() + failed.size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestChannelLookup)
#include "test_channel_lookup.moc"
