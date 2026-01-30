#ifndef DATABASE_FIXTURES_H
#define DATABASE_FIXTURES_H

#include "database/database.h"
#include "core/models/platform_type.h"
#include <QString>

/**
 * Fixture factory for database test setup
 */
namespace Fixtures {

/**
 * Create test account data
 */
struct TestAccount {
    QString id;
    QString username;
    QString displayName;
    QString accessToken;
    PlatformType platform;
};

TestAccount createTestAccount(PlatformType platform = PlatformType::Twitch,
                              const QString& username = "testuser");

/**
 * Create test channel data
 */
struct TestChannel {
    QString id;
    QString slug;
    QString displayName;
    PlatformType platform;
    QString accountId;
};

TestChannel createTestChannel(PlatformType platform = PlatformType::Twitch,
                              const QString& slug = "testchannel",
                              const QString& accountId = "");

/**
 * Populate database with test data
 */
void populateTestDatabase(Database* db);

/**
 * Clear all data from database
 */
void clearDatabase(Database* db);

}

#endif // DATABASE_FIXTURES_H
