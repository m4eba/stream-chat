#include <QtTest/QtTest>
#include "helpers/database_test_helper.h"
#include "services/channel_store.h"
#include "ui/channel_live_indicator.h"

class TestChannelLiveIndicator : public QObject {
    Q_OBJECT
    DatabaseTestHelper m_database;
    const ChannelKey m_xqc{PlatformType::Twitch, "xqc-id"};
    const ChannelKey m_other{PlatformType::Twitch, "other-id"};
    const ChannelKey m_kick{PlatformType::Kick, "xqc-id"};

    Channel offlineChannel() const {
        return Channel(m_xqc.channelId, "xqc", "xQc", m_xqc.platform);
    }

private slots:
    void initTestCase() {
        m_database.initialize();
        ChannelStore::instance()->initialize();
    }
    void init() {
        for (const auto& key : {m_xqc, m_other, m_kick}) {
            ChannelStore::instance()->addChannel(key, key.channelId, key.channelId);
        }
    }
    void cleanup() {
        const auto channels = ChannelStore::instance()->channels();
        for (const auto& channel : channels) ChannelStore::instance()->removeChannel(channel.key);
    }
    void followsLiveAndOfflineTransitions_data() {
        QTest::addColumn<int>("platform");
        QTest::newRow("twitch") << static_cast<int>(PlatformType::Twitch);
        QTest::newRow("kick") << static_cast<int>(PlatformType::Kick);
    }
    void followsLiveAndOfflineTransitions() {
        QFETCH(int, platform);
        const auto key = platform == static_cast<int>(PlatformType::Twitch) ? m_xqc : m_kick;
        ChannelLiveIndicator dot(Channel(key.channelId, "channel", "Channel", key.platform));
        QVERIFY(dot.isHidden());
        ChannelStore::instance()->setLiveStatus(key, true, 100);
        QVERIFY(!dot.isHidden());
        ChannelStore::instance()->setLiveStatus(key, false, 0);
        QVERIFY(dot.isHidden());
    }
    void usesCurrentStatusWhenTabIsOpened() {
        ChannelStore::instance()->setLiveStatus(m_xqc, true, 100);
        ChannelLiveIndicator dot(offlineChannel());
        QVERIFY(!dot.isHidden());
        dot.setChannel(offlineChannel());
        QVERIFY(!dot.isHidden());
    }
    void fallsBackUntilStoreEntryExists() {
        const ChannelKey key{PlatformType::Twitch, "new-channel"};
        Channel channel(key.channelId, "new-channel", "New Channel", key.platform);
        channel.setLive(true);
        ChannelLiveIndicator dot(channel);
        QVERIFY(!dot.isHidden());
        ChannelStore::instance()->addChannel(key, channel.name(), channel.displayName());
        QVERIFY(dot.isHidden());
        ChannelStore::instance()->setLiveStatus(key, true, 100);
        QVERIFY(!dot.isHidden());
    }
    void updatesEveryIndicatorForAChannel() {
        ChannelLiveIndicator mainTab(offlineChannel());
        ChannelLiveIndicator secondAccount(offlineChannel());
        ChannelLiveIndicator detachedTab(offlineChannel());
        ChannelStore::instance()->setLiveStatus(m_xqc, true, 100);
        QVERIFY(!mainTab.isHidden());
        QVERIFY(!secondAccount.isHidden());
        QVERIFY(!detachedTab.isHidden());
    }
    void includesSecondaryChannelsInSplitTabs() {
        ChannelLiveIndicator dot(offlineChannel());
        dot.setChannels({m_xqc, m_other});
        ChannelStore::instance()->setLiveStatus(m_other, true, 100);
        QVERIFY(!dot.isHidden());
        ChannelStore::instance()->setLiveStatus(m_xqc, true, 200);
        ChannelStore::instance()->setLiveStatus(m_other, false, 0);
        QVERIFY(!dot.isHidden());
        ChannelStore::instance()->setLiveStatus(m_xqc, false, 0);
        QVERIFY(dot.isHidden());
    }
    void tracksSplitChangesAndIgnoresUnrelatedPlatforms() {
        ChannelLiveIndicator dot(offlineChannel());
        ChannelStore::instance()->setLiveStatus(m_xqc, true, 100);
        QVERIFY(!dot.isHidden());
        dot.setChannels({m_other});
        QVERIFY(dot.isHidden());
        ChannelStore::instance()->setLiveStatus(m_kick, true, 100);
        QVERIFY(dot.isHidden());
        ChannelStore::instance()->setLiveStatus(m_other, true, 100);
        QVERIFY(!dot.isHidden());
        dot.setChannels({});
        QVERIFY(dot.isHidden());
    }
    void keepsPlatformsSeparate() {
        ChannelLiveIndicator dot(offlineChannel());
        ChannelStore::instance()->setLiveStatus(m_kick, true, 100);
        QVERIFY(dot.isHidden());
    }
    void followsResolvedChannelIdentifiers() {
        ChannelLiveIndicator dot(offlineChannel());
        const ChannelKey resolved{m_xqc.platform, "resolved-id"};
        ChannelStore::instance()->updateChannelId(m_xqc, resolved.channelId);
        ChannelStore::instance()->setLiveStatus(resolved, true, 100);
        QVERIFY(!dot.isHidden());
        ChannelStore::instance()->setLiveStatus(resolved, false, 0);
        QVERIFY(dot.isHidden());
    }
};

QTEST_MAIN(TestChannelLiveIndicator)
#include "test_channel_live_indicator.moc"
