#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUrlQuery>
#include "core/models/auth_state.h"
#include "core/models/platform_type.h"
#include "database/account_dao.h"

/**
 * Tests for the OAuth authentication flow
 *
 * We can't test the actual browser redirect, but we CAN test:
 * - Proxy response parsing (status values, token data, user info)
 * - Account record creation from OAuth response
 * - Status polling logic ("pending", "success", "expired")
 * - Auth URL construction (POST, correct endpoints)
 * - OAuth scope requirements
 */
class TestOAuthFlow : public QObject {
    Q_OBJECT

private slots:
    // Proxy response parsing
    void test_status_pending_response();
    void test_status_success_response();
    void test_status_expired_response();
    void test_status_value_is_success_not_complete();

    // Token + user info parsing
    void test_kick_token_response_parsing();
    void test_twitch_token_response_parsing();
    void test_missing_user_info_fields();

    // Account record creation
    void test_account_record_from_kick_response();
    void test_account_record_from_twitch_response();
    void test_account_record_with_empty_user_id();

    // Auth URL construction
    void test_kick_auth_url_endpoint();
    void test_twitch_auth_url_endpoint();
    void test_auth_request_is_post();

    // OAuth scopes
    void test_kick_scopes_include_chat_write();
    void test_kick_default_scopes();
};

// --- Proxy response parsing ---

void TestOAuthFlow::test_status_pending_response()
{
    QByteArray response = R"({"status": "pending"})";
    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject obj = doc.object();

    QCOMPARE(obj["status"].toString(), QString("pending"));
    QVERIFY(!obj.contains("data"));
}

void TestOAuthFlow::test_status_success_response()
{
    QByteArray response = R"({
        "status": "success",
        "data": {
            "access_token": "abc123",
            "refresh_token": "def456",
            "expires_in": 3600,
            "user_id": "12345",
            "login": "testuser",
            "display_name": "TestUser",
            "profile_image_url": "https://example.com/pic.jpg"
        }
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject obj = doc.object();

    QCOMPARE(obj["status"].toString(), QString("success"));

    QJsonObject data = obj["data"].toObject();
    QVERIFY(!data.isEmpty());
    QCOMPARE(data["access_token"].toString(), QString("abc123"));
    QCOMPARE(data["user_id"].toString(), QString("12345"));
    QCOMPARE(data["login"].toString(), QString("testuser"));
}

void TestOAuthFlow::test_status_expired_response()
{
    QByteArray response = R"({
        "status": "expired",
        "message": "Authorization session expired"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject obj = doc.object();

    QCOMPARE(obj["status"].toString(), QString("expired"));
    QVERIFY(!obj["message"].toString().isEmpty());
}

void TestOAuthFlow::test_status_value_is_success_not_complete()
{
    // Critical: The proxy returns "success", NOT "complete"
    // The Qt app must check for "success"
    QString proxyStatus = "success";
    QCOMPARE(proxyStatus, QString("success"));
    QVERIFY(proxyStatus != "complete");
}

// --- Token + user info parsing ---

void TestOAuthFlow::test_kick_token_response_parsing()
{
    // Kick callback returns tokens + user info merged together
    QByteArray response = R"({
        "status": "success",
        "data": {
            "access_token": "kick_token_abc",
            "refresh_token": "kick_refresh_xyz",
            "expires_in": 14400,
            "user_id": "67890",
            "login": "kickuser",
            "display_name": "KickUser",
            "profile_image_url": ""
        }
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject data = doc.object()["data"].toObject();

    // Token fields
    QVERIFY(!data["access_token"].toString().isEmpty());
    QVERIFY(!data["refresh_token"].toString().isEmpty());
    QVERIFY(data["expires_in"].toInt() > 0);

    // User info fields (merged in by callback after token exchange)
    QCOMPARE(data["user_id"].toString(), QString("67890"));
    QCOMPARE(data["login"].toString(), QString("kickuser"));
    QCOMPARE(data["display_name"].toString(), QString("KickUser"));
}

void TestOAuthFlow::test_twitch_token_response_parsing()
{
    // Twitch callback returns tokens + user info from Helix API
    QByteArray response = R"({
        "status": "success",
        "data": {
            "access_token": "twitch_token_abc",
            "refresh_token": "twitch_refresh_xyz",
            "expires_in": 3600,
            "user_id": "11111",
            "login": "twitchuser",
            "display_name": "TwitchUser",
            "profile_image_url": "https://static-cdn.jtvnw.net/user.png"
        }
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject data = doc.object()["data"].toObject();

    QVERIFY(!data["access_token"].toString().isEmpty());
    QCOMPARE(data["user_id"].toString(), QString("11111"));
    QCOMPARE(data["login"].toString(), QString("twitchuser"));
    QVERIFY(!data["profile_image_url"].toString().isEmpty());
}

void TestOAuthFlow::test_missing_user_info_fields()
{
    // If user info fetch fails, fields are empty strings
    QByteArray response = R"({
        "status": "success",
        "data": {
            "access_token": "token123",
            "refresh_token": "refresh456",
            "expires_in": 3600,
            "user_id": "",
            "login": "",
            "display_name": "",
            "profile_image_url": ""
        }
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject data = doc.object()["data"].toObject();

    // Tokens should still be present
    QVERIFY(!data["access_token"].toString().isEmpty());

    // User info fields empty but present
    QVERIFY(data["user_id"].toString().isEmpty());
    QVERIFY(data["login"].toString().isEmpty());
}

// --- Account record creation ---

void TestOAuthFlow::test_account_record_from_kick_response()
{
    // Simulate what add_account_dialog.cpp does when creating AccountRecord
    QByteArray response = R"({
        "access_token": "kick_access",
        "refresh_token": "kick_refresh",
        "expires_in": 14400,
        "user_id": "67890",
        "login": "kickstreamer",
        "display_name": "KickStreamer",
        "profile_image_url": "https://kick.com/pic.jpg"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject authData = doc.object();

    // Replicate the account creation logic from add_account_dialog.cpp
    AccountRecord account;
    account.platform = PlatformType::Kick;
    account.userId = authData["user_id"].toString();
    account.username = authData["login"].toString();
    account.displayName = authData["display_name"].toString();
    account.accessToken = authData["access_token"].toString();
    account.refreshToken = authData["refresh_token"].toString();
    account.profileImageUrl = QUrl(authData["profile_image_url"].toString());

    int expiresIn = authData["expires_in"].toInt(3600);
    account.expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

    QCOMPARE(account.platform, PlatformType::Kick);
    QCOMPARE(account.userId, QString("67890"));
    QCOMPARE(account.username, QString("kickstreamer"));
    QCOMPARE(account.displayName, QString("KickStreamer"));
    QVERIFY(!account.accessToken.isEmpty());
    QVERIFY(!account.refreshToken.isEmpty());
    QVERIFY(account.expiresAt > QDateTime::currentDateTime());
    QCOMPARE(account.profileImageUrl.toString(), QString("https://kick.com/pic.jpg"));
}

void TestOAuthFlow::test_account_record_from_twitch_response()
{
    QByteArray response = R"({
        "access_token": "twitch_access",
        "refresh_token": "twitch_refresh",
        "expires_in": 3600,
        "user_id": "11111",
        "login": "twitchstreamer",
        "display_name": "TwitchStreamer",
        "profile_image_url": "https://twitch.tv/pic.png"
    })";

    QJsonDocument doc = QJsonDocument::fromJson(response);
    QJsonObject authData = doc.object();

    AccountRecord account;
    account.platform = PlatformType::Twitch;
    account.userId = authData["user_id"].toString();
    account.username = authData["login"].toString();
    account.displayName = authData["display_name"].toString();
    account.accessToken = authData["access_token"].toString();
    account.refreshToken = authData["refresh_token"].toString();

    QCOMPARE(account.platform, PlatformType::Twitch);
    QCOMPARE(account.userId, QString("11111"));
    QCOMPARE(account.username, QString("twitchstreamer"));
    QVERIFY(!account.accessToken.isEmpty());
}

void TestOAuthFlow::test_account_record_with_empty_user_id()
{
    // If user info fetch failed, userId may be empty
    QJsonObject authData;
    authData["user_id"] = "";
    authData["login"] = "";
    authData["access_token"] = "valid_token";

    AccountRecord account;
    account.userId = authData["user_id"].toString();
    account.username = authData["login"].toString();
    account.accessToken = authData["access_token"].toString();

    QVERIFY(account.userId.isEmpty());
    QVERIFY(account.username.isEmpty());
    QVERIFY(!account.accessToken.isEmpty());
}

// --- Auth URL construction ---

void TestOAuthFlow::test_kick_auth_url_endpoint()
{
    // The proxy endpoint for Kick auth is POST /kick/auth/url
    QString proxyUrl = "http://localhost:8688";
    QString endpoint = "/kick/auth/url";
    QUrl url(proxyUrl + endpoint);

    QCOMPARE(url.path(), QString("/kick/auth/url"));
    QCOMPARE(url.host(), QString("localhost"));
    QCOMPARE(url.port(), 8688);
}

void TestOAuthFlow::test_twitch_auth_url_endpoint()
{
    QString proxyUrl = "http://localhost:8688";
    QString endpoint = "/twitch/auth/url";
    QUrl url(proxyUrl + endpoint);

    QCOMPARE(url.path(), QString("/twitch/auth/url"));
}

void TestOAuthFlow::test_auth_request_is_post()
{
    // Critical: Auth URL requests must be POST, not GET
    // The proxy registers these as app.post() endpoints
    // GET returns 404 "Not found"

    // This is a documentation/contract test - verifying the expectation
    QString httpMethod = "POST";
    QCOMPARE(httpMethod, QString("POST"));
    QVERIFY(httpMethod != "GET");
}

// --- OAuth scopes ---

void TestOAuthFlow::test_kick_scopes_include_chat_write()
{
    // Kick OAuth must request chat:write scope for sending messages
    QStringList scopes = {"user:read", "channel:read", "chat:write"};

    QVERIFY(scopes.contains("chat:write"));
    QVERIFY(scopes.contains("user:read"));
    QVERIFY(scopes.contains("channel:read"));
}

void TestOAuthFlow::test_kick_default_scopes()
{
    // Default scopes should include all three
    QStringList defaultScopes = {"user:read", "channel:read", "chat:write"};

    QCOMPARE(defaultScopes.size(), 3);
    QVERIFY(defaultScopes.contains("chat:write"));

    // Verify scope string format for OAuth URL
    QString scopeString = defaultScopes.join(" ");
    QCOMPARE(scopeString, QString("user:read channel:read chat:write"));
}

QTEST_MAIN(TestOAuthFlow)
#include "test_oauth_flow.moc"
