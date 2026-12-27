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
    void aNewTokenLogsInAgainIfTheOldOneFailed() {
        const auto login = [](const QString& token) {
            return std::make_shared<AuthenticatedAuthState>(PlatformType::Twitch, "1", "bob", "Bob", token, "refresh",
                                                            QDateTime::currentDateTime().addSecs(3600));
        };
        const QByteArray url = qgetenv("STREAMCHAT_TWITCH_IRC_URL");
        qputenv("STREAMCHAT_TWITCH_IRC_URL", server.serverUrl().toString().toUtf8());
        provider = std::make_unique<TwitchChatProvider>();
        qputenv("STREAMCHAT_TWITCH_IRC_URL", url);
        provider->setAuthState(login("old"));
        provider->connectToChannel("1", "example");
        QTRY_VERIFY(received.contains("PASS oauth:old"));

        // Twitch may keep the connection after it declined the login
        provider->setAuthState(login("old"));
        QCOMPARE(provider->connectionState(), ConnectionState::Connecting);
        provider->setAuthState(login("new"));
        QTRY_VERIFY(received.contains("PASS oauth:new"));

        // After the last attempt
        server.pauseAccepting();
        peer->abort();
        QTRY_COMPARE(provider->connectionState(), ConnectionState::Reconnecting);
        for (int i = 0; i < 10 && provider->connectionState() != ConnectionState::Error; ++i) {  // Without the pauses
            for (auto* timer : provider->findChildren<QTimer*>()) if (timer->isSingleShot()) timer->stop();
            QVERIFY(QMetaObject::invokeMethod(provider.get(), "onDisconnected"));
        }
        QCOMPARE(provider->connectionState(), ConnectionState::Error);
        server.resumeAccepting();
        provider->setAuthState(login("newer"));
        QTRY_VERIFY(received.contains("PASS oauth:newer"));
        peer->sendTextMessage(":server 001 bob :Welcome");
        QTRY_COMPARE(provider->connectionState(), ConnectionState::Connected);

        received.clear();
        provider->setAuthState(login("refreshed"));  // Doesn't interrupt a chat that works
        QTest::qWait(50);
        QCOMPARE(provider->connectionState(), ConnectionState::Connected);
        QCOMPARE(received, QStringList());
    }
};
QTEST_GUILESS_MAIN(TestTwitchProtocol)
#include "test_twitch_protocol.moc"
