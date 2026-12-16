#include <QtTest/QtTest>
#include <QWebSocketServer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QScopeGuard>
#include "providers/kick/kick_chat_provider.h"
#include "helpers/database_test_helper.h"
#include "helpers/http_test_server.h"
#include "database/database.h"

class TestKickProtocol : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
    HttpTestServer http;
    QWebSocketServer server{"kick-test", QWebSocketServer::NonSecureMode};
    QPointer<QWebSocket> peer;
    QStringList received;
    std::unique_ptr<KickChatProvider> provider;

    void send(const QString& event, const QJsonObject& data = {}, const QString& channel = {}) {
        QJsonObject frame{{"event", event}, {"data", QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))}};
        if (!channel.isEmpty()) frame["channel"] = channel;
        peer->sendTextMessage(QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact)));
    }
    void start() {
        http.responseBody = R"({"id":5000000001,"user_id":5000000002,"chatroom":{"id":5000000003}})";
        provider->connectToChannel("old", "example");
        QTRY_VERIFY(peer);
        QTRY_VERIFY(!received.isEmpty());
    }
private slots:
    void initTestCase() {
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QWebSocketServer::newConnection, this, [this]() {
            peer = server.nextPendingConnection();
            connect(peer, &QWebSocket::textMessageReceived, this, [this](const QString& text) { received.append(text); });
            connect(peer, &QWebSocket::disconnected, peer, &QObject::deleteLater);
            send("pusher:connection_established", {{"socket_id", "1.2"}, {"activity_timeout", 60}});
        });
    }
    void init() {
        database.initialize();
        received.clear();
        http.requestCount = 0;
        http.status = 200;
        http.delayMs = 0;
        provider = std::make_unique<KickChatProvider>(server.serverUrl(), http.url(), http.url());
    }
    void cleanup() {
        provider.reset();
        if (peer) peer->abort();
        QCoreApplication::processEvents();
        peer.clear();
        database.cleanup();
    }
    void subscribesToChatroomNotChannelOrUser() {
        start();
        const auto subscription = QJsonDocument::fromJson(received.first().toUtf8()).object();
        QCOMPARE(subscription["event"].toString(), QString("pusher:subscribe"));
        QCOMPARE(subscription["data"].toObject()["channel"].toString(), QString("chatrooms.5000000003.v2"));
        QCOMPARE(provider->connectionState(), ConnectionState::Connecting);
        send("pusher_internal:subscription_succeeded", {}, "chatrooms.wrong.v2");
        QTest::qWait(10);
        QCOMPARE(provider->connectionState(), ConnectionState::Connecting);
        send("pusher_internal:subscription_succeeded", {}, "chatrooms.5000000003.v2");
        QTRY_COMPARE(provider->connectionState(), ConnectionState::Connected);
        QCOMPARE(provider->currentChannelId(), QString("5000000001"));
        send("pusher:ping");
        QTRY_COMPARE(received.size(), 2);
        QCOMPARE(QJsonDocument::fromJson(received.last().toUtf8()).object()["event"].toString(), QString("pusher:pong"));
    }
    void staleCacheGetsRefreshed() {
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("INSERT INTO kick_channel_cache VALUES ('example', '1', '2', '3', 1)"));
        start();
        QCOMPARE(http.requestCount, 1);
        QVERIFY(received.first().contains("5000000003"));
    }
    void productionProviderUsesConfiguredPusherEndpoint() {
        const auto previous = qgetenv("STREAMCHAT_KICK_WS_URL");
        const auto restore = qScopeGuard([previous]() {
            if (previous.isNull()) qunsetenv("STREAMCHAT_KICK_WS_URL");
            else qputenv("STREAMCHAT_KICK_WS_URL", previous);
        });
        qputenv("STREAMCHAT_KICK_WS_URL", server.serverUrl().toEncoded());
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("INSERT INTO kick_channel_cache VALUES ('example', '5000000003', '5000000001', '5000000002', strftime('%s', 'now'))"));
        provider = std::make_unique<KickChatProvider>();
        provider->connectToChannel("old", "example");
        const auto* socket = provider->findChild<QWebSocket*>();
        QVERIFY(socket);
        QCOMPARE(socket->requestUrl(), server.serverUrl());
        QTRY_VERIFY(peer);
        QTRY_VERIFY(!received.isEmpty());
        QCOMPARE(http.requestCount, 0);
        send("pusher_internal:subscription_succeeded", {}, "chatrooms.5000000003.v2");
        QTRY_COMPARE(provider->connectionState(), ConnectionState::Connected);
    }
    void rejectsMalformedChannelResponse() {
        http.responseBody = R"({"id":123,"chatroom":{}})";
        QSignalSpy errors(provider.get(), &ChatProvider::errorOccurred);
        provider->connectToChannel("123", "example");
        QTRY_COMPARE(errors.size(), 1);
        QCOMPARE(provider->connectionState(), ConnectionState::Error);
        QVERIFY(!peer);
    }
    void ignoresLateHttpAfterDisconnect() {
        http.delayMs = 100;
        http.responseBody = R"({"id":123,"user_id":456,"chatroom":{"id":668}})";
        provider->connectToChannel("123", "example");
        QTRY_COMPARE(http.requestCount, 1);
        provider->disconnectFromChannel();
        QTest::qWait(150);
        QCOMPARE(provider->connectionState(), ConnectionState::Disconnected);
        QVERIFY(!peer);
    }
    void deletedProviderIgnoresPendingHttp() {
        http.delayMs = 100;
        provider->connectToChannel("123", "example");
        QTRY_COMPARE(http.requestCount, 1);
        provider.reset();
        QTest::qWait(150);
        QVERIFY(!peer);
    }
    void pusherErrorIsReported() {
        start();
        QSignalSpy errors(provider.get(), &ChatProvider::errorOccurred);
        send("pusher:error", {{"message", "App key not in this cluster"}, {"code", 4001}});
        QTRY_COMPARE(errors.size(), 1);
        QCOMPARE(provider->connectionState(), ConnectionState::Error);
    }
    void sendsRepliesWithTheBroadcasterIdentifier() {
        start();
        provider->setAuthState(std::make_shared<AuthenticatedAuthState>(
            PlatformType::Kick, "123", "user", "User", "test-access", "test-refresh",
            QDateTime::currentDateTime().addSecs(3600)));
        http.responseBody = R"({"data":{"is_sent":true,"message_id":"sent-id"}})";
        http.requestCount = 0;
        provider->sendReply("Hello chat", "reply-id");
        QTRY_COMPARE(http.requestCount, 1);
        const auto request = http.lastRequest;
        QVERIFY(request.contains("Authorization: Bearer test-access"));
        const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
        QCOMPARE(body["broadcaster_user_id"].toInteger(), qint64(5000000002));
        QCOMPARE(body["content"].toString(), QString("Hello chat"));
        QCOMPARE(body["reply_to_message_id"].toString(), QString("reply-id"));
        QCOMPARE(body["type"].toString(), QString("user"));
    }
    void malformedSendResponseIsRejected() {
        start();
        provider->setAuthState(std::make_shared<AuthenticatedAuthState>(
            PlatformType::Kick, "123", "user", "User", "test-access", "test-refresh",
            QDateTime::currentDateTime().addSecs(3600)));
        http.responseBody = "{}";
        QSignalSpy errors(provider.get(), &ChatProvider::errorOccurred);
        provider->sendMessage("Hello chat");
        QTRY_COMPARE(errors.size(), 1);
    }
    void parsesRealMessageFrames() {
        start();
        QSignalSpy messages(provider.get(), &ChatProvider::messageReceived);
        QFile frames(QString(TEST_FIXTURE_DIR) + "/kick_pusher_frames.jsonl");
        QVERIFY(frames.open(QIODevice::ReadOnly));
        int count = 0;
        while (!frames.atEnd()) {
            auto frame = QJsonDocument::fromJson(frames.readLine()).object();
            if (frame["event"].toString() != "App\\Events\\ChatMessageEvent") continue;
            frame["channel"] = "chatrooms.5000000003.v2";
            peer->sendTextMessage(QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact)));
            ++count;
        }
        QTRY_COMPARE(messages.size(), count);
        QCOMPARE(count, 4);
        const auto emote = qvariant_cast<ChatMessage>(messages[0][0]);
        QCOMPARE(emote.rawContent(), QString("KEKW"));
        QCOMPARE(emote.nativeEmotes().size(), 1);
        const auto reply = qvariant_cast<ChatMessage>(messages.last()[0]);
        QVERIFY(reply.isReply());
        QCOMPARE(reply.replyToUsername(), QString("replied_to_user"));
    }
};
QTEST_GUILESS_MAIN(TestKickProtocol)
#include "test_kick_protocol.moc"
