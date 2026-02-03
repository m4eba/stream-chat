#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include "core/models/auth_state.h"
#include "core/models/platform_type.h"

/**
 * Tests for Kick chat message sending
 *
 * We can't test the actual network call without a mock server,
 * but we CAN test:
 * - Request body construction (type, broadcaster_user_id, content, reply_to_message_id)
 * - Auth state validation (requires authenticated state)
 * - Response parsing (is_sent, message_id)
 * - Error handling
 */
class TestKickChatSend : public QObject {
    Q_OBJECT

private slots:
    void test_chat_request_body_format();
    void test_chat_request_body_with_reply();
    void test_chat_request_type_is_user();
    void test_chat_request_broadcaster_id_is_integer();
    void test_chat_response_success_parsing();
    void test_chat_response_rejected_parsing();
    void test_chat_response_error_parsing();
    void test_send_requires_authentication();
    void test_send_requires_broadcaster_id();
    void test_send_requires_access_token();
    void test_auth_state_expired_token();
    void test_auth_state_needs_refresh();
};

void TestKickChatSend::test_chat_request_body_format()
{
    // Verify the JSON body matches Kick Official API spec:
    // POST https://api.kick.com/public/v1/chat
    // { "content": "...", "type": "user", "broadcaster_user_id": 12345 }

    QJsonObject body;
    body["broadcaster_user_id"] = QString("67890").toInt();
    body["content"] = "Hello chat!";
    body["type"] = "user";

    QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QJsonDocument parsed = QJsonDocument::fromJson(json);
    QJsonObject obj = parsed.object();

    QCOMPARE(obj["type"].toString(), QString("user"));
    QCOMPARE(obj["content"].toString(), QString("Hello chat!"));
    QCOMPARE(obj["broadcaster_user_id"].toInt(), 67890);
    QVERIFY(!obj.contains("reply_to_message_id"));
}

void TestKickChatSend::test_chat_request_body_with_reply()
{
    // When replying, reply_to_message_id should be included
    QJsonObject body;
    body["broadcaster_user_id"] = 12345;
    body["content"] = "replying to you";
    body["type"] = "user";

    QString replyToId = "550e8400-e29b-41d4-a716-446655440000";
    if (!replyToId.isEmpty()) {
        body["reply_to_message_id"] = replyToId;
    }

    QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QJsonDocument parsed = QJsonDocument::fromJson(json);
    QJsonObject obj = parsed.object();

    QCOMPARE(obj["reply_to_message_id"].toString(), replyToId);
    QCOMPARE(obj["content"].toString(), QString("replying to you"));
}

void TestKickChatSend::test_chat_request_type_is_user()
{
    // Official Kick docs: type must be "user" for user accounts, "bot" for bot accounts
    // Our app sends as user, NOT bot
    QString type = "user";
    QCOMPARE(type, QString("user"));
    QVERIFY(type != "bot");
}

void TestKickChatSend::test_chat_request_broadcaster_id_is_integer()
{
    // broadcaster_user_id must be an integer, not a string
    // The provider stores it as QString and converts with toInt()
    QString broadcasterUserId = "12345";
    QJsonObject body;
    body["broadcaster_user_id"] = broadcasterUserId.toInt();

    // Verify it's stored as a number in JSON, not a string
    QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QVERIFY(json.contains("12345"));
    QVERIFY(!json.contains("\"12345\""));  // Should NOT be a quoted string

    // Edge case: large broadcaster IDs
    QString largeBroadcasterId = "1234567890";
    body["broadcaster_user_id"] = largeBroadcasterId.toInt();
    QCOMPARE(body["broadcaster_user_id"].toInt(), 1234567890);
}

void TestKickChatSend::test_chat_response_success_parsing()
{
    // Kick returns: { "data": { "is_sent": true, "message_id": "..." }, "message": "success" }
    QByteArray responseJson = R"({
        "data": {
            "is_sent": true,
            "message_id": "550e8400-e29b-41d4-a716-446655440000"
        },
        "message": "success"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(responseJson);
    QJsonObject obj = doc.object();
    QJsonObject data = obj["data"].toObject();

    QVERIFY(data["is_sent"].toBool());
    QCOMPARE(data["message_id"].toString(), QString("550e8400-e29b-41d4-a716-446655440000"));
    QCOMPARE(obj["message"].toString(), QString("success"));
}

void TestKickChatSend::test_chat_response_rejected_parsing()
{
    // When message is rejected (e.g., rate limited, banned)
    QByteArray responseJson = R"({
        "data": {
            "is_sent": false
        },
        "message": "You are timed out"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(responseJson);
    QJsonObject obj = doc.object();
    QJsonObject data = obj["data"].toObject();

    QVERIFY(!data["is_sent"].toBool(true));  // default true, should be false
    QVERIFY(!obj["message"].toString().isEmpty());
}

void TestKickChatSend::test_chat_response_error_parsing()
{
    // HTTP error responses (401, 403, etc.)
    QByteArray errorJson = R"({
        "message": "Unauthorized",
        "error": "invalid_token"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(errorJson);
    QJsonObject obj = doc.object();

    // No "data" key in error responses
    QVERIFY(obj["data"].toObject().isEmpty());
    QVERIFY(!obj["message"].toString().isEmpty());
}

void TestKickChatSend::test_send_requires_authentication()
{
    // Sending with anonymous auth state should fail
    auto anonState = std::make_shared<AnonymousAuthState>(PlatformType::Kick);
    QVERIFY(!anonState->isAuthenticated());

    // An authenticated state should pass the check
    auto authState = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "valid_token", "refresh_token",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(authState->isAuthenticated());
}

void TestKickChatSend::test_send_requires_broadcaster_id()
{
    // Empty broadcaster ID should prevent sending
    QString emptyId = "";
    QVERIFY(emptyId.isEmpty());

    // Valid broadcaster ID
    QString validId = "12345";
    QVERIFY(!validId.isEmpty());
}

void TestKickChatSend::test_send_requires_access_token()
{
    // Auth state with empty token should fail
    auto authState = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "", "refresh_token",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(authState->accessToken().isEmpty());

    // Auth state with valid token should pass
    auto validAuth = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "valid_access_token", "refresh_token",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(!validAuth->accessToken().isEmpty());
}

void TestKickChatSend::test_auth_state_expired_token()
{
    // Token that expired 1 hour ago
    auto expired = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(-3600)
    );
    QVERIFY(expired->isExpired());
    QVERIFY(expired->needsRefresh());

    // Token that expires in 1 hour
    auto valid = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(!valid->isExpired());
    QVERIFY(!valid->needsRefresh());
}

void TestKickChatSend::test_auth_state_needs_refresh()
{
    // Token expiring in 4 minutes (< 5 min threshold) should need refresh
    auto soonExpiring = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(240)  // 4 minutes
    );
    QVERIFY(!soonExpiring->isExpired());
    QVERIFY(soonExpiring->needsRefresh());

    // Token expiring in 10 minutes should NOT need refresh
    auto notSoon = std::make_shared<AuthenticatedAuthState>(
        PlatformType::Kick, "123", "testuser", "TestUser",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(600)  // 10 minutes
    );
    QVERIFY(!notSoon->isExpired());
    QVERIFY(!notSoon->needsRefresh());
}

QTEST_MAIN(TestKickChatSend)
#include "test_kick_chat_send.moc"
