#include <QtTest/QtTest>
#include "fixtures/emote_fixtures.h"

class TestEmoteParsing : public QObject {
    Q_OBJECT

private slots:
    void testGlobalEmoteParsing();
    void testChannelEmoteParsing();
    void testMixedEmoteParsing();
    void testProviderFiltering();
    void testEmoteValidation();
    void testEmoteUrls();

};

void TestEmoteParsing::testGlobalEmoteParsing() {
    QList<Emote> emotes = Fixtures::globalEmotes();

    QVERIFY(emotes.size() > 0);
    QCOMPARE(emotes.size(), 4);

    // Verify all are Twitch emotes
    for (const auto& emote : emotes) {
        QCOMPARE(emote.provider(), EmoteProvider::Twitch);
        QVERIFY(emote.isValid());
    }

    // Verify specific emote
    QCOMPARE(emotes[0].code(), QString("Kappa"));
}

void TestEmoteParsing::testChannelEmoteParsing() {
    QList<Emote> emotes = Fixtures::channelEmotes("testchannel");

    QVERIFY(emotes.size() > 0);

    // Should have multiple providers
    QSet<EmoteProvider> providers;
    for (const auto& emote : emotes) {
        providers.insert(emote.provider());
        QVERIFY(emote.isValid());
    }

    // Verify we have BTTV, 7TV, FFZ
    QVERIFY(providers.contains(EmoteProvider::BetterTTV));
    QVERIFY(providers.contains(EmoteProvider::SevenTV));
    QVERIFY(providers.contains(EmoteProvider::FrankerFaceZ));
}

void TestEmoteParsing::testMixedEmoteParsing() {
    QList<Emote> emotes = Fixtures::mixedEmotes();

    QVERIFY(emotes.size() > 0);

    // Should have mix of providers
    QSet<EmoteProvider> providers;
    for (const auto& emote : emotes) {
        providers.insert(emote.provider());
    }

    // Should have at least Twitch and one other provider
    QVERIFY(providers.size() > 1);
    QVERIFY(providers.contains(EmoteProvider::Twitch));
}

void TestEmoteParsing::testProviderFiltering() {
    // Get emotes from specific provider
    QList<Emote> bttvEmotes = Fixtures::emotesForProvider("BTTV");
    QList<Emote> seventvEmotes = Fixtures::emotesForProvider("7TV");
    QList<Emote> ffzEmotes = Fixtures::emotesForProvider("FFZ");

    QVERIFY(bttvEmotes.size() > 0);
    QVERIFY(seventvEmotes.size() > 0);
    QVERIFY(ffzEmotes.size() > 0);

    // Verify each list contains only that provider
    for (const auto& emote : bttvEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::BetterTTV);
    }

    for (const auto& emote : seventvEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::SevenTV);
    }

    for (const auto& emote : ffzEmotes) {
        QCOMPARE(emote.provider(), EmoteProvider::FrankerFaceZ);
    }
}

void TestEmoteParsing::testEmoteValidation() {
    QList<Emote> emotes = Fixtures::globalEmotes();

    // All emotes should be valid
    for (const auto& emote : emotes) {
        QVERIFY(emote.isValid());
        QVERIFY(!emote.code().isEmpty());
        QVERIFY(!emote.id().isEmpty());
    }
}

void TestEmoteParsing::testEmoteUrls() {
    QList<Emote> emotes = Fixtures::globalEmotes();

    // Each emote should have a URL
    for (const auto& emote : emotes) {
        QUrl url = emote.url1x();
        QVERIFY(!url.isEmpty());
        // URL should have a scheme
        QVERIFY(!url.scheme().isEmpty());
    }
}

QTEST_MAIN(TestEmoteParsing)
#include "test_emote_parsing.moc"
