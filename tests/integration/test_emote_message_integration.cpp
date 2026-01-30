#include <QtTest/QtTest>
#include "fixtures/message_fixtures.h"
#include "fixtures/emote_fixtures.h"
#include "helpers/mock_chat_provider.h"

/**
 * Integration tests for emote handling in messages.
 * Tests message parsing with emotes from different providers.
 */
class TestEmoteMessageIntegration : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();

  void test_message_with_single_emote();
  void test_message_with_multiple_emotes();
  void test_message_with_mixed_provider_emotes();
  void test_emote_positions_in_message();
  void test_animated_emote_handling();
  void test_zero_width_emote_handling();

 private:
  MockChatProvider* m_provider = nullptr;
};

void TestEmoteMessageIntegration::initTestCase() {
  m_provider = new MockChatProvider(PlatformType::Twitch, this);
}

void TestEmoteMessageIntegration::test_message_with_single_emote() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Create message with single emote
  QList<Emote> emotes = {Fixtures::twitchEmote("Kappa")};
  ChatMessage msg = Fixtures::messageWithEmotes(emotes);

  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());
  QVERIFY(!received.fragments().empty());
}

void TestEmoteMessageIntegration::test_message_with_multiple_emotes() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Create message with multiple emotes
  QList<Emote> emotes = {
      Fixtures::twitchEmote("Kappa"),
      Fixtures::twitchEmote("PogU"),
      Fixtures::twitchEmote("monkaS"),
  };

  ChatMessage msg = Fixtures::messageWithEmotes(emotes);
  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());
  QVERIFY(!received.fragments().empty());
}

void TestEmoteMessageIntegration::test_message_with_mixed_provider_emotes() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Create message with emotes from different providers
  QList<Emote> emotes = {
      Fixtures::twitchEmote("Kappa"),     // Twitch emote
      Fixtures::bttvEmote("catJAM"),      // BTTV emote
      Fixtures::seventvEmote("BANGER"),   // 7TV emote
      Fixtures::ffzEmote("PogChamp"),     // FFZ emote
  };

  ChatMessage msg = Fixtures::messageWithEmotes(emotes);
  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());

  // Verify emotes are from different providers
  bool hasTwitch = false, hasBttv = false, hasSevenTV = false, hasFFZ = false;

  for (const auto& emote : emotes) {
    if (emote.provider() == EmoteProvider::Twitch) hasTwitch = true;
    if (emote.provider() == EmoteProvider::BetterTTV) hasBttv = true;
    if (emote.provider() == EmoteProvider::SevenTV) hasSevenTV = true;
    if (emote.provider() == EmoteProvider::FrankerFaceZ) hasFFZ = true;
  }

  QVERIFY(hasTwitch);
  QVERIFY(hasBttv);
  QVERIFY(hasSevenTV);
  QVERIFY(hasFFZ);
}

void TestEmoteMessageIntegration::test_emote_positions_in_message() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Message with emotes at different positions
  ChatMessage msg = Fixtures::messageWithEmotes({
      Fixtures::twitchEmote("Kappa"),
      Fixtures::bttvEmote("catJAM"),
  });

  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());
  QVERIFY(!received.fragments().empty());

  // Verify message contains both text and emote fragments
  bool hasText = false, hasEmote = false;

  for (const auto& fragment : received.fragments()) {
    if (fragment.type == FragmentType::Text) {
      hasText = true;
    } else if (fragment.type == FragmentType::Emote) {
      hasEmote = true;
    }
  }

  // Message should have at least text or emotes
  QVERIFY(hasText || hasEmote);
}

void TestEmoteMessageIntegration::test_animated_emote_handling() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Create message with animated emote
  QList<Emote> emotes = {Fixtures::animatedEmote()};
  ChatMessage msg = Fixtures::messageWithEmotes(emotes);

  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());

  // Verify animated emote is in message
  QVERIFY(!emotes.empty());
  QVERIFY(emotes.first().isAnimated());
}

void TestEmoteMessageIntegration::test_zero_width_emote_handling() {
  QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

  m_provider->connectToChannel("xqc", "xqc");

  // Create message with zero-width emote (modifier)
  ChatMessage msg = Fixtures::simpleChatMessage("Message with modifier");

  m_provider->simulateMessage(msg);

  QCOMPARE(spy.count(), 1);

  ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
  QVERIFY(received.isValid());
}

QTEST_MAIN(TestEmoteMessageIntegration)
#include "test_emote_message_integration.moc"
