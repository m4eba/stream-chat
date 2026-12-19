#include <QtTest>
#include "emotes/emote_cache.h"
#include "helpers/desktop_test_harness.h"
#include "providers/kick/kick_message.h"
#include "providers/twitch/twitch_message.h"
#include "services/message_fragments.h"

// What the live connections and the raw logs share
class TestMessageParsing : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static ChatMessage twitch(const QString& tags, const QString& text) {
        const auto line = TwitchMessage::parseLine("@" + tags + " :viewer!viewer@localhost PRIVMSG #alpha :" + text);
        return line ? TwitchMessage::parseChatMessage(*line, "1", "alpha") : ChatMessage();
    }
    static ChatMessage text(const QString& content) { return ChatMessage("m", "1", ChatUser(), content, PlatformType::Twitch); }
    // "text|[Kappa]|@Anna|<https://...>"
    static QString fragments(const ChatMessage& message, bool withEmotes = true) {
        QStringList parts;
        for (const auto& fragment : parseMessageFragments(message, "parsing", withEmotes)) {
            switch (fragment.type) {
                case FragmentType::Text: parts.append(fragment.text); break;
                case FragmentType::Emote: parts.append("[" + fragment.text + "]"); break;
                case FragmentType::Mention: parts.append("@" + fragment.text); break;
                case FragmentType::Link: parts.append("<" + fragment.url + ">"); break;
            }
        }
        return parts.join('|');
    }
    static std::optional<ChatMessage> kick(const QString& content, const QJsonArray& badges = {},
                                           const KickMessage::SubscriberBadges& images = {}) {
        return KickMessage::parse({{"id", "k1"}, {"content", content}, {"created_at", "2026-03-01T12:00:00Z"},
            {"sender", QJsonObject{{"id", 7}, {"username", "Viewer"}, {"slug", "viewer"},
                {"identity", QJsonObject{{"color", "#ff0000"}, {"badges", badges}}}}}}, "9", images);
    }

private slots:
    void initTestCase() {
        app = std::make_unique<DesktopTestHarness>();
        QVERIFY(QMetaObject::invokeMethod(EmoteCache::instance(), "on7TVEmoteAdded", Qt::DirectConnection,
            Q_ARG(QString, "parsing"), Q_ARG(Emote, Emote("e1", "catJAM", EmoteProvider::SevenTV, QUrl("https://e.test/1")))));
    }

    void twitchBadgesAndRoles() {
        const auto user = twitch("badges=broadcaster/1,subscriber/12,vip/1,moderator/1;display-name=Viewer;color=#00FF00", "hi").user();
        QCOMPARE(user.badges().size(), 4);
        QCOMPARE(user.badges()[1].id, QString("subscriber/12"));
        QCOMPARE(user.badges()[1].name, QString("subscriber"));
        QVERIFY(user.isBroadcaster() && user.isSubscriber() && user.isVip() && user.isModerator());
        QCOMPARE(user.color(), QColor("#00FF00"));
        const auto plain = twitch("display-name=Viewer;badges=", "hi").user();
        QVERIFY(plain.badges().isEmpty() && !plain.isModerator() && plain.color().isValid());
    }
    void twitchLoginAndTags() {
        // The login is only in the prefix when the display name is localized
        QCOMPARE(twitch(QString::fromUtf8("display-name=視聴者"), "hi").user().username(), QString("viewer"));
        const auto message = twitch("id=a;first-msg=1;msg-id=highlighted-message;reply-parent-msg-id=p;reply-parent-user-login=anna;tmi-sent-ts=5000", "hi: there");
        QVERIFY(message.isFirstMessage() && message.isHighlighted() && message.isReply());
        QCOMPARE(message.rawContent(), QString("hi: there"));
        QCOMPARE(message.replyToId(), QString("p"));
        QCOMPARE(message.replyToUsername(), QString("anna"));
        QCOMPARE(message.timestamp(), QDateTime::fromMSecsSinceEpoch(5000));
        QCOMPARE(TwitchMessage::parseLine("@a=1\\s2\\:3\\\\4\\n5\\r6 PING")->tags.value("a"), QString("1 2;3\\4\n5\r6"));
        QVERIFY(!TwitchMessage::parseLine("@only=tags"));
        QVERIFY(!TwitchMessage::parseLine(":only.prefix"));
    }
    void twitchEmotePositions() {
        const auto message = twitch("emotes=25:0-4,12-16/88:6-10", "Kappa Hello Kappa");
        QCOMPARE(message.nativeEmotes().size(), 3);
        QCOMPARE(fragments(message), QString("[Kappa]| |[Hello]| |[Kappa]"));
        // Positions count the characters of "/me", which are gone from the text
        const auto action = twitch("emotes=25:14-18", "\x01" "ACTION waves Kappa\x01");
        QCOMPARE(action.messageType(), MessageType::Action);
        QCOMPARE(action.rawContent(), QString("waves Kappa"));
        QCOMPARE(fragments(action), QString("waves |[Kappa]"));
    }
    void emotesMentionsLinksAndEmoji() {
        QCOMPARE(fragments(text("look catJAM at this")), QString("look |[catJAM]| at this"));
        QCOMPARE(fragments(text("look catJAM at this"), false), QString("look catJAM at this"));
        QCOMPARE(fragments(text("see https://a.test/b?c=1 now")), QString("see |<https://a.test/b?c=1>| now"));
        QCOMPARE(fragments(text("hey @Anna, and @bob's")), QString("hey |@Anna|, and |@bob|'s"));
        QCOMPARE(fragments(text("a @ b")), QString("a @ b"));
        QCOMPARE(fragments(text(QString::fromUtf8("nice 😀 one"))), QString::fromUtf8("nice |[😀]| one"));
        QCOMPARE(fragments(text("\x01" "ACTION dances\x01")), QString("dances"));
    }
    void ownEmotesOnlyInWhatWasSentFromHere() {
        const ConnectionKey chat{PlatformType::Twitch, "parsing", 5};
        ChatMessage sent(QString(ChatMessage::SENT_PREFIX) + "1", "1", ChatUser(), "hi catJAM", PlatformType::Twitch);
        QVERIFY(sent.isSentFromHere() && !text("hi").isSentFromHere());
        QCOMPARE(parseLiveFragments(sent, chat).size(), size_t(2));
    }
    void kickMessages() {
        const auto message = kick("hi [emote:37221:KEKW] there [emote:1:Pog]");
        QVERIFY(message);
        QCOMPARE(message->rawContent(), QString("hi KEKW there Pog"));
        QCOMPARE(fragments(*message), QString("hi |[KEKW]| there |[Pog]"));
        QCOMPARE(message->user().color(), QColor("#ff0000"));
        QCOMPARE(message->timestamp().toUTC(), QDateTime({2026, 3, 1}, {12, 0}, Qt::UTC));
        QVERIFY(!KickMessage::parse({{"content", "no sender"}, {"id", "1"}}, "9", {}));
        const QJsonObject data{{"id", "1"}};
        QCOMPARE(KickMessage::frameData({{"data", data}}), data);
        QCOMPARE(KickMessage::frameData({{"data", R"({"id":"1"})"}}), data);
    }
    void kickBadges() {
        QJsonArray badges;
        const QStringList types{"vip", "founder", "og", "moderator", "broadcaster", "verified", "staff", "subscriber", "sidekick", "trainwreckstv"};
        for (const QString& type : types) badges.append(QJsonObject{{"type", type}, {"text", type}});
        const auto user = kick("hi", badges)->user();
        QVERIFY(user.isVip() && user.isModerator() && user.isBroadcaster() && user.isSubscriber());
        QSet<QUrl> images;
        for (const auto& badge : user.badges()) {
            QVERIFY2(badge.imageUrl.toString().startsWith("data:image/svg+xml;base64,"), qPrintable(badge.id));
            images.insert(badge.imageUrl);
        }
        QCOMPARE(images.size(), types.size());
        QVERIFY(kick("hi", {QJsonObject{{"type", "new one"}}})->user().badges().first().imageUrl.isEmpty());

        images.clear();
        const QList<int> gifts{1, 5, 10, 25, 50, 100, 150, 200, 250, 300, 350, 400, 450, 500};
        for (int count : gifts) {
            const auto gifter = [](int n) {
                return kick("hi", {QJsonObject{{"type", "sub_gifter"}, {"count", n}}})->user().badges().first().imageUrl;
            };
            images.insert(gifter(count));
            QCOMPARE(gifter(count + 1), gifter(count));
        }
        QCOMPARE(images.size(), gifts.size());
    }
    void kickSubscriberBadgesGoByMonths() {
        const auto badge = [](int months, const QString& url) {
            return QJsonObject{{"months", months}, {"badge_image", QJsonObject{{"src", url}}}};
        };
        const auto images = KickMessage::parseSubscriberBadges({badge(1, "https://b.test/1"), badge(6, "https://b.test/6"), badge(12, "")});
        QCOMPARE(images.size(), 2);
        const auto image = [&](int months) {
            return kick("hi", {QJsonObject{{"type", "subscriber"}, {"count", months}}}, images)->user().badges().first().imageUrl;
        };
        QCOMPARE(image(3), QUrl("https://b.test/1"));
        QCOMPARE(image(20), QUrl("https://b.test/6"));
        QCOMPARE(image(0).scheme(), QString("data"));  // The default one
    }
};
QTEST_MAIN(TestMessageParsing)
#include "test_message_parsing.moc"
