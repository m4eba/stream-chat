#include "database_fixtures.h"
#include "database/account_dao.h"
#include "database/channel_dao.h"
#include <QUuid>

namespace Fixtures {

TestAccount createTestAccount(PlatformType platform, const QString& username) {
    TestAccount account;
    account.id = QUuid::createUuid().toString();
    account.username = username;
    account.displayName = username;
    account.accessToken = "test-token-" + QUuid::createUuid().toString();
    account.platform = platform;
    return account;
}

TestChannel createTestChannel(PlatformType platform, const QString& slug, const QString& accountId) {
    TestChannel channel;
    channel.id = QUuid::createUuid().toString();
    channel.slug = slug;
    channel.displayName = slug;
    channel.platform = platform;
    channel.accountId = accountId.isEmpty() ? QUuid::createUuid().toString() : accountId;
    return channel;
}

void populateTestDatabase(Database* db) {
    if (!db) {
        return;
    }

    // Create test accounts
    auto twitchAccount = createTestAccount(PlatformType::Twitch, "twitch_user");
    auto kickAccount = createTestAccount(PlatformType::Kick, "kick_user");

    // Create test channels
    auto twitchChannel = createTestChannel(PlatformType::Twitch, "twitch_channel", twitchAccount.id);
    auto kickChannel = createTestChannel(PlatformType::Kick, "kick_channel", kickAccount.id);

    // Insert into database
    // This would use AccountDAO and ChannelDAO
    // For now, this is a placeholder for the test setup
}

void clearDatabase(Database* db) {
    if (!db) {
        return;
    }

    // Clear all tables
    // This would delete all records from accounts, channels, tabs, messages, etc.
}

}
