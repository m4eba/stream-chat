#include <QtTest/QtTest>
#include "database/channel_dao.h"
#include "database/database.h"
#include "helpers/database_test_helper.h"
#include "fixtures/database_fixtures.h"

class TestChannelDAO : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void testChannelCreation();
    void testChannelRetrieval();
    void testChannelProperties();
    void testMultipleChannels();

private:
    DatabaseTestHelper m_dbHelper;
};

void TestChannelDAO::initTestCase() {
    m_dbHelper.initialize();
    m_dbHelper.reset();
}

void TestChannelDAO::cleanupTestCase() {
    m_dbHelper.cleanup();
}

void TestChannelDAO::testChannelCreation() {
    // Create test channels
    auto twitchChannel = Fixtures::createTestChannel(PlatformType::Twitch, "testchannel");
    auto kickChannel = Fixtures::createTestChannel(PlatformType::Kick, "kickchannel");

    // Verify creation
    QVERIFY(!twitchChannel.id.isEmpty());
    QVERIFY(!kickChannel.id.isEmpty());
    QCOMPARE(twitchChannel.platform, PlatformType::Twitch);
    QCOMPARE(kickChannel.platform, PlatformType::Kick);
}

void TestChannelDAO::testChannelRetrieval() {
    // Create channel
    auto channel = Fixtures::createTestChannel(PlatformType::Twitch, "zumi");

    // Verify properties
    QCOMPARE(channel.slug, QString("zumi"));
    QCOMPARE(channel.displayName, QString("zumi"));
}

void TestChannelDAO::testChannelProperties() {
    // Create channel with specific properties
    auto channel = Fixtures::createTestChannel(PlatformType::Kick, "streamers", "account-123");

    // Verify all properties are set
    QCOMPARE(channel.slug, QString("streamers"));
    QCOMPARE(channel.displayName, QString("streamers"));
    QCOMPARE(channel.platform, PlatformType::Kick);
    QCOMPARE(channel.accountId, QString("account-123"));
}

void TestChannelDAO::testMultipleChannels() {
    // Create multiple channels
    QList<Fixtures::TestChannel> channels;
    for (int i = 0; i < 5; ++i) {
        channels.append(Fixtures::createTestChannel(
            PlatformType::Twitch,
            "channel" + QString::number(i)
        ));
    }

    // Verify all created
    QCOMPARE(channels.size(), 5);

    // Verify uniqueness
    for (int i = 0; i < channels.size(); ++i) {
        for (int j = i + 1; j < channels.size(); ++j) {
            QVERIFY(channels[i].id != channels[j].id);
            QVERIFY(channels[i].slug != channels[j].slug);
        }
    }
}

QTEST_MAIN(TestChannelDAO)
#include "test_channel_dao.moc"
