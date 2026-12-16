#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <memory>
#include "emotes/emote_cache.h"

class TestEmoteCache : public QObject {
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void emptyCache();
    void diskLookupAndChannelPrecedence();
    void searchLimits_data();
    void searchLimits();
    void invalidDiskCache_data();
    void invalidDiskCache();
    void liveUpdatesRespectProviderAndChannel();
    void unloadAndClearDisk();

private:
    Emote emote(const QString& id, const QString& code, EmoteProvider provider = EmoteProvider::SevenTV);
    bool writeCache(const QString& name, const QList<Emote>& emotes, qint64 age = 0);
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<EmoteCache> m_cache;
    QByteArray m_oldCacheHome;
};

Emote TestEmoteCache::emote(const QString& id, const QString& code, EmoteProvider provider)
{
    return Emote(id, code, provider, QUrl("https://example.test/1x.webp"),
                 QUrl("https://example.test/2x.webp"), QUrl(), true, true, 56, 28);
}

bool TestEmoteCache::writeCache(const QString& name, const QList<Emote>& emotes, qint64 age)
{
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/emotes";
    if (!QDir().mkpath(directory)) return false;
    QJsonArray array;
    for (const Emote& value : emotes) array.append(value.toJson());
    const QJsonObject root{{"version", 1}, {"timestamp", QDateTime::currentSecsSinceEpoch() - age},
                           {"emotes", array}};
    QFile file(directory + "/" + name + ".json");
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(root).toJson()) > 0;
}

void TestEmoteCache::init()
{
    m_directory = std::make_unique<QTemporaryDir>();
    QVERIFY(m_directory->isValid());
    m_oldCacheHome = qgetenv("XDG_CACHE_HOME");
    qputenv("XDG_CACHE_HOME", m_directory->path().toUtf8());
    m_cache = std::make_unique<EmoteCache>();
}

void TestEmoteCache::cleanup()
{
    m_cache.reset();
    if (m_oldCacheHome.isNull()) qunsetenv("XDG_CACHE_HOME");
    else qputenv("XDG_CACHE_HOME", m_oldCacheHome);
    m_directory.reset();
}

void TestEmoteCache::emptyCache()
{
    m_cache->loadFromDisk();
    QVERIFY(!m_cache->isLoaded());
    QVERIFY(!m_cache->isChannelLoaded("unknown"));
    QVERIFY(!m_cache->findEmote("unknown").isValid());
    QVERIFY(m_cache->findEmotes("unknown text").isEmpty());
    QVERIFY(m_cache->getGlobalEmotes().isEmpty());
    QVERIFY(m_cache->getChannelEmotes("unknown").isEmpty());
    QVERIFY(m_cache->getAllEmotes("unknown").isEmpty());
    QVERIFY(m_cache->searchEmotes("unknown").isEmpty());
}

void TestEmoteCache::diskLookupAndChannelPrecedence()
{
    const Emote global = emote("global", "Smile", EmoteProvider::Twitch);
    const Emote channel = emote("channel", "Smile");
    QVERIFY(writeCache("global", {global, emote("other", "Wave"), Emote()}));
    QVERIFY(writeCache("channel_42", {channel}));
    m_cache->loadFromDisk();

    QCOMPARE(m_cache->getGlobalEmotes().size(), 2);
    QCOMPARE(m_cache->getChannelEmotes("42").size(), 1);
    QVERIFY(m_cache->isChannelLoaded("42"));
    QVERIFY(!m_cache->isLoaded()); // Disk loading still permits a network refresh.
    QCOMPARE(m_cache->findEmote("Smile"), global);
    QCOMPARE(m_cache->findEmote("Smile", "42"), channel);
    QCOMPARE(m_cache->findEmote("Smile", "other"), global);
    QVERIFY(!m_cache->findEmote("smile", "42").isValid());
    QCOMPARE(m_cache->findEmotes("Smile  missing Wave Smile! Smile", "42"),
             QList<Emote>({channel, emote("other", "Wave"), channel}));
    const Emote restored = m_cache->findEmote("Smile", "42");
    QVERIFY(restored.isAnimated());
    QVERIFY(restored.isZeroWidth());
    QCOMPARE(restored.baseWidth(), 56);
    QCOMPARE(restored.url2x(), channel.url2x());
    QCOMPARE(m_cache->searchEmotes("sMi", "42", 1), QList<Emote>({channel}));
    QCOMPARE(m_cache->getAllEmotes("42").size(), 3);
}

void TestEmoteCache::searchLimits_data()
{
    QTest::addColumn<int>("limit");
    QTest::newRow("zero") << 0;
    QTest::newRow("negative") << -1;
}

void TestEmoteCache::searchLimits()
{
    QFETCH(int, limit);
    QVERIFY(writeCache("global", {emote("1", "Smile")}));
    m_cache->loadFromDisk();
    QVERIFY(m_cache->searchEmotes("Smile", QString(), limit).isEmpty());
}

void TestEmoteCache::invalidDiskCache_data()
{
    QTest::addColumn<bool>("expired");
    QTest::newRow("expired") << true;
    QTest::newRow("corrupt-json") << false;
}

void TestEmoteCache::invalidDiskCache()
{
    QFETCH(bool, expired);
    for (const QString& name : {QString("global"), QString("channel_42")}) {
        QVERIFY(writeCache(name, {emote("1", "Smile")}, expired ? 86401 : 0));
        if (!expired) {
            QFile file(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/emotes/" + name + ".json");
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write("{invalid-json"), qint64(13));
        }
    }
    m_cache->loadFromDisk();
    QVERIFY(m_cache->getAllEmotes("42").isEmpty());
    QVERIFY(!m_cache->isChannelLoaded("42"));
}

void TestEmoteCache::liveUpdatesRespectProviderAndChannel()
{
    const Emote twitch = emote("shared-id", "TwitchSmile", EmoteProvider::Twitch);
    QVERIFY(writeCache("global", {twitch}));
    QVERIFY(writeCache("channel_42", {twitch}));
    m_cache->loadFromDisk();
    SevenTVProvider* provider = m_cache->findChild<SevenTVProvider*>();
    QVERIFY(provider);
    QSignalSpy added(m_cache.get(), &EmoteCache::emoteAdded);
    QSignalSpy removed(m_cache.get(), &EmoteCache::emoteRemoved);

    emit provider->emoteRemoved(QString(), "shared-id");
    emit provider->emoteRemoved("42", "shared-id");
    QCOMPARE(m_cache->findEmote("TwitchSmile"), twitch);
    QCOMPARE(m_cache->findEmote("TwitchSmile", "42"), twitch);
    QCOMPARE(removed.count(), 0);

    const Emote live = emote("shared-id", "LiveSmile");
    emit provider->emoteAdded(QString(), live);
    emit provider->emoteAdded("42", live);
    emit provider->emoteAdded("43", live);
    QCOMPARE(added.count(), 3);
    QCOMPARE(added.at(1).at(0).toString(), QString("42"));
    QCOMPARE(added.at(1).at(1).value<Emote>(), live);
    QCOMPARE(m_cache->findEmote("LiveSmile", "42"), live);
    emit provider->emoteRemoved(QString(), "shared-id");
    emit provider->emoteRemoved("42", "shared-id");
    QVERIFY(!m_cache->findEmote("LiveSmile", "42").isValid());
    QCOMPARE(m_cache->findEmote("LiveSmile", "43"), live);
    QCOMPARE(m_cache->findEmote("TwitchSmile"), twitch);
    QCOMPARE(removed.count(), 2);
    QCOMPARE(removed.at(1).at(0).toString(), QString("42"));
    emit provider->emoteRemoved("42", "shared-id");
    QCOMPARE(removed.count(), 2);
}

void TestEmoteCache::unloadAndClearDisk()
{
    QVERIFY(writeCache("global", {emote("global", "Wave")}));
    QVERIFY(writeCache("channel_42", {emote("channel", "Smile")}));
    m_cache->loadFromDisk();
    m_cache->unloadChannelEmotes("42");
    QVERIFY(!m_cache->isChannelLoaded("42"));
    QVERIFY(!m_cache->findEmote("Smile", "42").isValid());
    QVERIFY(m_cache->findEmote("Wave").isValid());
    m_cache->loadFromDisk();
    QVERIFY(m_cache->findEmote("Smile", "42").isValid());
    m_cache->clearDiskCache();
    EmoteCache empty;
    empty.loadFromDisk();
    QVERIFY(empty.getAllEmotes("42").isEmpty());
    QVERIFY(m_cache->findEmote("Smile", "42").isValid());
}

QTEST_MAIN(TestEmoteCache)
#include "test_emote_cache.moc"
