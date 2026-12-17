#include <QtTest/QtTest>
#include <QWebSocketServer>
#include "providers/twitch/twitch_chat_provider.h"

class TestTwitchProtocol : public QObject {
    Q_OBJECT
    QWebSocketServer server{"twitch-test", QWebSocketServer::NonSecureMode};
    QPointer<QWebSocket> peer;
    QStringList received;
    std::unique_ptr<TwitchChatProvider> provider;
private slots:
    void initTestCase() {
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QWebSocketServer::newConnection, this, [this]() {
            peer = server.nextPendingConnection();
            connect(peer, &QWebSocket::textMessageReceived, this, [this](const QString& line) { received.append(line); });
            connect(peer, &QWebSocket::disconnected, peer, &QObject::deleteLater);
        });
    }
    void init() {
        received.clear();
        provider = std::make_unique<TwitchChatProvider>();
        provider->findChild<QWebSocket*>()->open(server.serverUrl());
        QTRY_VERIFY(peer);
        QTRY_VERIFY(received.size() >= 3); // CAP, PASS, NICK
        received.clear();
    }
    void cleanup() {
        provider.reset();
        if (peer) peer->abort();
        QCoreApplication::processEvents();
        peer.clear();
    }
    void respondsToPingPayload() {
        peer->sendTextMessage("PING :test-payload\r\n");
        QTRY_COMPARE(received.size(), 1);
        QCOMPARE(received.first(), QString("PONG :test-payload"));
    }
    void parsesEscapedTagsAndBatchedMessages() {
        QSignalSpy messages(provider.get(), &ChatProvider::messageReceived);
        peer->sendTextMessage("@id=1;user-id=123;login=user;display-name=User\\sName :user!user@host PRIVMSG #example :hello\r\n"
                              "@id=2;user-id=123;login=user;display-name=User\\\\sName :user!user@host PRIVMSG #example :world\r\n");
        QTRY_COMPARE(messages.size(), 2);
        QCOMPARE(qvariant_cast<ChatMessage>(messages[0][0]).user().displayName(), QString("User Name"));
        QCOMPARE(qvariant_cast<ChatMessage>(messages[1][0]).user().displayName(), QString("User\\sName"));
    }
    void usersWithoutColorKeepOneDefaultColor() {
        QSignalSpy messages(provider.get(), &ChatProvider::messageReceived);
        QSignalSpy selfUpdates(provider.get(), &ChatProvider::selfUserUpdated);
        QString lines;
        for (int i = 0; i < 10; ++i) {
            lines += QString("@id=%1;user-id=123;color=;display-name=SomeUser :someuser!someuser@host PRIVMSG #example :hello\r\n").arg(i);
        }
        // USERSTATE has no user-id, but is what colors the user's own sent messages
        peer->sendTextMessage(lines + "@color=;display-name=SomeUser :tmi.twitch.tv USERSTATE #example\r\n");
        QTRY_COMPARE(selfUpdates.size(), 1);
        QCOMPARE(messages.size(), 10);
        const QColor expected = qvariant_cast<ChatUser>(selfUpdates[0][0]).color();
        QVERIFY(expected.isValid());
        for (const auto& message : messages) {
            QCOMPARE(qvariant_cast<ChatMessage>(message[0]).user().color(), expected);
        }
    }
    void chosenColorIsKept() {
        QSignalSpy messages(provider.get(), &ChatProvider::messageReceived);
        peer->sendTextMessage("@id=1;user-id=123;color=#1E90FF;display-name=SomeUser :someuser!someuser@host PRIVMSG #example :hello\r\n");
        QTRY_COMPARE(messages.size(), 1);
        QCOMPARE(qvariant_cast<ChatMessage>(messages[0][0]).user().color(), QColor("#1E90FF"));
    }
    void malformedPrefixesDoNotProduceMessages() {
        QSignalSpy messages(provider.get(), &ChatProvider::messageReceived);
        peer->sendTextMessage("@invalid\r\n:invalid\r\n");
        QTest::qWait(20);
        QVERIFY(messages.isEmpty());
    }
    void rejectsIrcCommandInjection() {
        peer->sendTextMessage(":server 001 user :Welcome\r\n");
        QTRY_COMPARE(provider->connectionState(), ConnectionState::Connected);
        QSignalSpy errors(provider.get(), &ChatProvider::errorOccurred);
        provider->sendMessage("hello\r\nJOIN #other");
        provider->sendReply("hello", "id\r\nJOIN #other");
        QCOMPARE(errors.size(), 2);
        QTest::qWait(20);
        QVERIFY(received.isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestTwitchProtocol)
#include "test_twitch_protocol.moc"
