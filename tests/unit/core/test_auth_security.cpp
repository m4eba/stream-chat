#include <QtTest/QtTest>
#include "core/models/auth_state.h"
#include "core/models/platform_type.h"

/**
 * Authentication state and security tests
 * Token expiration, refresh thresholds, state transitions
 */
class TestAuthSecurity : public QObject {
    Q_OBJECT

private slots:
    // Auth state types
    void test_anonymous_state_not_authenticated();
    void test_authenticated_state_is_authenticated();
    void test_anonymous_state_platform();

    // Token expiration
    void test_token_not_expired_when_future();
    void test_token_expired_when_past();
    void test_token_expired_at_exact_time();
    void invalidExpiryRequiresRefresh() {
        AuthenticatedAuthState state(PlatformType::Twitch, "1", "user", "User", "test-token", "refresh", {});
        QVERIFY(state.isExpired());
        QVERIFY(state.needsRefresh());
    }

    // Refresh threshold (5 minutes)
    void test_needs_refresh_within_threshold();
    void test_no_refresh_outside_threshold();
    void test_needs_refresh_when_expired();
    void test_refresh_threshold_boundary();

    // Token accessors
    void test_access_token_getter();
    void test_refresh_token_getter();
    void test_token_mutability();

    // User info
    void test_user_info_accessors();
    void test_profile_image_url();

    // Platform-specific auth states
    void test_kick_auth_state();
    void test_twitch_auth_state();
};

void TestAuthSecurity::test_anonymous_state_not_authenticated()
{
    AnonymousAuthState anonState(PlatformType::Kick);
    QVERIFY(!anonState.isAuthenticated());
}

void TestAuthSecurity::test_authenticated_state_is_authenticated()
{
    AuthenticatedAuthState authState(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(authState.isAuthenticated());
}

void TestAuthSecurity::test_anonymous_state_platform()
{
    AnonymousAuthState kickAnon(PlatformType::Kick);
    QCOMPARE(kickAnon.platform(), PlatformType::Kick);

    AnonymousAuthState twitchAnon(PlatformType::Twitch);
    QCOMPARE(twitchAnon.platform(), PlatformType::Twitch);
}

void TestAuthSecurity::test_token_not_expired_when_future()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(!state.isExpired());
}

void TestAuthSecurity::test_token_expired_when_past()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(-3600)
    );
    QVERIFY(state.isExpired());
}

void TestAuthSecurity::test_token_expired_at_exact_time()
{
    // Token expiring right now should be considered expired
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime()
    );
    QVERIFY(state.isExpired());
}

void TestAuthSecurity::test_needs_refresh_within_threshold()
{
    // Token expiring in 2 minutes (< 5 min threshold) needs refresh
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(120)
    );
    QVERIFY(!state.isExpired());
    QVERIFY(state.needsRefresh());
}

void TestAuthSecurity::test_no_refresh_outside_threshold()
{
    // Token expiring in 30 minutes does NOT need refresh
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(1800)
    );
    QVERIFY(!state.isExpired());
    QVERIFY(!state.needsRefresh());
}

void TestAuthSecurity::test_needs_refresh_when_expired()
{
    // Already expired tokens definitely need refresh
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(-60)
    );
    QVERIFY(state.isExpired());
    QVERIFY(state.needsRefresh());
}

void TestAuthSecurity::test_refresh_threshold_boundary()
{
    // Just outside the five-minute refresh window, with room for clock progress.
    AuthenticatedAuthState atBoundary(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(301)
    );
    QVERIFY(!atBoundary.needsRefresh());

    // 299 seconds: < 300, so DOES need refresh
    AuthenticatedAuthState justUnder(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(299)
    );
    QVERIFY(justUnder.needsRefresh());
}

void TestAuthSecurity::test_access_token_getter()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "my_access_token", "my_refresh_token",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QCOMPARE(state.accessToken(), QString("my_access_token"));
}

void TestAuthSecurity::test_refresh_token_getter()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "access", "my_refresh_token",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QCOMPARE(state.refreshToken(), QString("my_refresh_token"));
}

void TestAuthSecurity::test_token_mutability()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "old_token", "old_refresh",
        QDateTime::currentDateTime().addSecs(100)
    );

    // Tokens should be updatable (for refresh flow)
    state.setAccessToken("new_token");
    QCOMPARE(state.accessToken(), QString("new_token"));

    state.setRefreshToken("new_refresh");
    QCOMPARE(state.refreshToken(), QString("new_refresh"));

    QDateTime newExpiry = QDateTime::currentDateTime().addSecs(7200);
    state.setExpiresAt(newExpiry);
    QCOMPARE(state.expiresAt(), newExpiry);
    QVERIFY(!state.isExpired());
}

void TestAuthSecurity::test_user_info_accessors()
{
    AuthenticatedAuthState state(
        PlatformType::Kick, "42", "johndoe", "John Doe",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );

    QCOMPARE(state.userId(), QString("42"));
    QCOMPARE(state.username(), QString("johndoe"));
    QCOMPARE(state.displayName(), QString("John Doe"));
}

void TestAuthSecurity::test_profile_image_url()
{
    QUrl imageUrl("https://example.com/profile.jpg");

    AuthenticatedAuthState state(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600),
        imageUrl
    );

    QCOMPARE(state.profileImageUrl(), imageUrl);

    // Empty URL when not provided
    AuthenticatedAuthState noImage(
        PlatformType::Kick, "123", "user", "User",
        "token", "refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );
    QVERIFY(noImage.profileImageUrl().isEmpty());
}

void TestAuthSecurity::test_kick_auth_state()
{
    AuthenticatedAuthState kickAuth(
        PlatformType::Kick, "kick_123", "kickuser", "KickUser",
        "kick_token", "kick_refresh",
        QDateTime::currentDateTime().addSecs(14400)  // 4 hours
    );

    QCOMPARE(kickAuth.platform(), PlatformType::Kick);
    QVERIFY(kickAuth.isAuthenticated());
    QVERIFY(!kickAuth.isExpired());
}

void TestAuthSecurity::test_twitch_auth_state()
{
    AuthenticatedAuthState twitchAuth(
        PlatformType::Twitch, "twitch_456", "twitchuser", "TwitchUser",
        "twitch_token", "twitch_refresh",
        QDateTime::currentDateTime().addSecs(3600)
    );

    QCOMPARE(twitchAuth.platform(), PlatformType::Twitch);
    QVERIFY(twitchAuth.isAuthenticated());
    QVERIFY(!twitchAuth.isExpired());
}

QTEST_MAIN(TestAuthSecurity)
#include "test_auth_security.moc"
