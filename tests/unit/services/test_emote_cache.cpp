#include <QtTest/QtTest>
#include "fixtures/emote_fixtures.h"

class TestEmoteCache : public QObject {
    Q_OBJECT

private slots:
    void testEmoteCacheInitialization();
    void testGlobalEmoteLoading();
    void testChannelEmoteLoading();
    void testMixedEmoteCaching();
    void testEmoteByProvider();
    void testAnimatedEmotes();
    void testEmoteEquality();

};

void TestEmoteCache::testEmoteCacheInitialization() {
    // Test fixture creates valid emotes
    QList<Emote> emotes = Fixtures::globalEmotes();

    QVERIFY(emotes.size() > 0);
    QCOMPARE(emotes.size(), 4); // Kappa, PogU, monkas, pepeG

    // Verify each is valid
    for (const auto& emote : emotes) {
        QVERIFY(emote.isValid());
        QVERIFY(!emote.code().isEmpty());
        QVERIFY(!emote.id().isEmpty());
    }
}

void TestEmoteCache::testGlobalEmoteLoading() {
    QList<Emote> emotes = Fixtures::globalEmotes();

    // Should have Twitch global emotes
    QCOMPARE(emotes.size(), 4);

    // Check first emote is Kappa
    QCOMPARE(emotes[0].code(), QString("Kappa"));
    QCOMPARE(emotes[0].provider(), EmoteProvider::Twitch);
}

void TestEmoteCache::testChannelEmoteLoading() {
    QList<Emote> emotes = Fixtures::channelEmotes("testchannel");

    QVERIFY(emotes.size() > 0);

    // Should have mix of BTTV, 7TV, FFZ
    bool hasBTTV = false, has7TV = false, hasFFZ = false;

    for (const auto& emote : emotes) {
        if (emote.provider() == EmoteProvider::BetterTTV) hasBTTV = true;
        if (emote.provider() == EmoteProvider::SevenTV) has7TV = true;
        if (emote.provider() == EmoteProvider::FrankerFaceZ) hasFFZ = true;
    }

    QVERIFY(hasBTTV);
    QVERIFY(has7TV);
    QVERIFY(hasFFZ);
}

void TestEmoteCache::testMixedEmoteCaching() {
    QList<Emote> mixed = Fixtures::mixedEmotes();

    // Should be at least global + channel emotes
    QVERIFY(mixed.size() > 0);

    // Should contain both Twitch and other providers
    bool hasTwitch = false, hasOther = false;

    for (const auto& emote : mixed) {
        if (emote.provider() == EmoteProvider::Twitch) {
            hasTwitch = true;
        } else {
            hasOther = true;
        }
    }

    QVERIFY(hasTwitch);
    QVERIFY(hasOther);
}

void TestEmoteCache::testEmoteByProvider() {
    QList<Emote> twitchEmotes = Fixtures::emotesForProvider("Twitch");
    QList<Emote> bttvEmotes = Fixtures::emotesForProvider("BTTV");
    QList<Emote> ffzEmotes = Fixtures::emotesForProvider("FFZ");

    QVERIFY(twitchEmotes.size() > 0);
    QVERIFY(bttvEmotes.size() > 0);
    QVERIFY(ffzEmotes.size() > 0);

    // Verify each provider's emotes match
    for (const auto& emote : twitchEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::Twitch);
    }

    for (const auto& emote : bttvEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::BetterTTV);
    }

    for (const auto& emote : ffzEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::FrankerFaceZ);
    }
}

void TestEmoteCache::testAnimatedEmotes() {
    QList<Emote> animated = Fixtures::animatedEmotes();

    QVERIFY(animated.size() > 0);

    // All should be animated
    for (const auto& emote : animated) {
        QVERIFY(emote.isAnimated());
    }
}

void TestEmoteCache::testEmoteEquality() {
    Emote e1 = Fixtures::twitchEmote("Kappa", "25");
    Emote e2 = Fixtures::twitchEmote("Kappa", "25");
    Emote e3 = Fixtures::twitchEmote("PogU", "305954156");

    // Same ID and provider should be equal
    // Emote equality is based on ID and provider, not code
    QCOMPARE(e1, e2);
    QVERIFY(e1.id() == e2.id());
    QVERIFY(e1.provider() == e2.provider());

    // Different ID should not be equal
    QVERIFY(!(e1 == e3));
    QVERIFY(e1.id() != e3.id());
}

QTEST_MAIN(TestEmoteCache)
#include "test_emote_cache.moc"
