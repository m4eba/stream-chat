#include <QtTest/QtTest>
#include "database/channel_dao.h"
#include "helpers/database_test_helper.h"
#include "helpers/http_test_server.h"
#include "services/channel_picture_updater.h"
#include "services/channel_store.h"

class TestChannelPictures : public QObject {
    Q_OBJECT
    DatabaseTestHelper m_database;
    HttpTestServer m_server;
    const ChannelKey m_kick{PlatformType::Kick, "668"};
    const ChannelKey m_twitch{PlatformType::Twitch, "42"};
    const QUrl m_old{"https://example.com/old.webp"};

    QUrl saved(const ChannelKey& key) const {
        return ChannelDao().getChannelByChannelId(key.platform, key.channelId).profileImageUrl;
    }

private slots:
    void initTestCase() {
        qputenv("STREAMCHAT_PROXY_URL", m_server.url().toString().toUtf8());
        m_database.initialize();
        ChannelStore::instance()->initialize();
    }
    void init() { m_server.status = 200; }
    void cleanup() {
        ChannelStore::instance()->removeChannel(m_kick);
        ChannelStore::instance()->removeChannel(m_twitch);
    }
    void cleanupTestCase() { m_database.cleanup(); }

    void replacesOutdatedKickPicture() {
        ChannelStore::instance()->addChannel(m_kick, "Example", "Example", m_old);
        m_server.responseBody = R"({"id":668,"user":{"profile_pic":"https://example.com/new.webp"}})";
        ChannelPictureUpdater updater(nullptr, m_server.url().toString() + "channels/");
        QSignalSpy found(&updater, &ChannelPictureUpdater::pictureFound);
        updater.refresh();
        QTRY_COMPARE(found.count(), 1);
        QVERIFY(m_server.lastRequest.startsWith("GET /channels/example "));
        QCOMPARE(ChannelStore::instance()->channel(m_kick)->profileImageUrl, QUrl("https://example.com/new.webp"));
        QCOMPARE(saved(m_kick), QUrl("https://example.com/new.webp"));
    }
    void replacesOutdatedTwitchPicture() {
        ChannelStore::instance()->addChannel(m_twitch, "Example", "Example", m_old);
        m_server.responseBody = R"({"id":"42","profile_image_url":"https://example.com/new.png"})";
        ChannelPictureUpdater updater(nullptr, m_server.url().toString());
        updater.refresh();
        QTRY_COMPARE(saved(m_twitch), QUrl("https://example.com/new.png"));
        QVERIFY(m_server.lastRequest.startsWith("GET /twitch/users/example "));
    }
    void keepsPictureWithoutAnswer_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::newRow("request failed") << 500 << QByteArray("{}");
        QTest::newRow("no picture") << 200 << QByteArray(R"({"user":{"profile_pic":null}})");
    }
    void keepsPictureWithoutAnswer() {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        ChannelStore::instance()->addChannel(m_kick, "Example", "Example", m_old);
        m_server.status = status;
        m_server.responseBody = body;
        const int before = m_server.requestCount;
        ChannelPictureUpdater updater(nullptr, m_server.url().toString());
        updater.refresh();
        QTRY_COMPARE(m_server.requestCount, before + 1);
        QTest::qWait(100);
        QCOMPARE(saved(m_kick), m_old);
    }
};
QTEST_GUILESS_MAIN(TestChannelPictures)
#include "test_channel_pictures.moc"
