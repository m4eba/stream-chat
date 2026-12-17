#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>
#include <QDebug>

bool Database::migrate()
{
    QSqlQuery query(m_db);
    if (!query.exec("PRAGMA foreign_keys = OFF") || !m_db.transaction()) return false;
    const bool success = migrateSchema() && query.exec("PRAGMA foreign_key_check") && !query.next();
    bool committed = false;
    if (success) committed = m_db.commit();
    if (!committed) m_db.rollback();
    const bool restored = query.exec("PRAGMA foreign_keys = ON");
    return committed && restored;
}

bool Database::migrateSchema()
{
    int currentVersion = schemaVersion();
    QSqlQuery query(m_db);

    // Migration from version 1 to 2: Change channels UNIQUE constraint
    // Old: UNIQUE(platform, channel_id)
    // New: UNIQUE(platform, channel_id, account_id)
    if (currentVersion < 2) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 2";

        // SQLite doesn't support ALTER TABLE to modify constraints
        // Need to recreate the table

        // Create new table with updated constraint
        if (!query.exec(R"(
            CREATE TABLE IF NOT EXISTS channels_new (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                platform TEXT NOT NULL,
                channel_id TEXT NOT NULL,
                name TEXT NOT NULL,
                display_name TEXT,
                is_live INTEGER DEFAULT 0,
                viewer_count INTEGER DEFAULT 0,
                game_name TEXT,
                stream_title TEXT,
                profile_image_url TEXT,
                is_favorite INTEGER DEFAULT 0,
                is_open INTEGER DEFAULT 0,
                tab_order INTEGER DEFAULT 0,
                account_id INTEGER,
                created_at INTEGER DEFAULT (strftime('%s', 'now')),
                updated_at INTEGER DEFAULT (strftime('%s', 'now')),
                UNIQUE(platform, channel_id, account_id),
                FOREIGN KEY (account_id) REFERENCES accounts(id) ON DELETE SET NULL
            )
        )")) {
            qCritical() << "Migration v2: Failed to create new channels table:" << query.lastError().text();
            return false;
        }

        // Copy data from old table
        if (!query.exec(R"(
            INSERT INTO channels_new (id, platform, channel_id, name, display_name, is_live,
                viewer_count, game_name, stream_title, profile_image_url, is_favorite,
                is_open, tab_order, account_id, created_at, updated_at)
            SELECT id, platform, channel_id, name, display_name, is_live,
                viewer_count, game_name, stream_title, profile_image_url, is_favorite,
                is_open, tab_order, account_id, created_at, updated_at
            FROM channels
        )")) {
            qCritical() << "Migration v2: Failed to copy channels data:" << query.lastError().text();
            return false;
        }

        // Drop old table
        if (!query.exec("DROP TABLE channels")) {
            qCritical() << "Migration v2: Failed to drop old channels table:" << query.lastError().text();
            return false;
        }

        // Rename new table
        if (!query.exec("ALTER TABLE channels_new RENAME TO channels")) {
            qCritical() << "Migration v2: Failed to rename channels table:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 2 complete";
    }

    // Migration to version 3: Add emote_usage and emote_favorites tables
    if (currentVersion < 3) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 3";

        // Drop old emote_usage table if it exists (it may have wrong schema)
        query.exec("DROP TABLE IF EXISTS emote_usage");
        query.exec("DROP INDEX IF EXISTS idx_emote_usage_channel");

        // emote_usage table (per channel + account)
        if (!query.exec(R"(
            CREATE TABLE emote_usage (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                emote_code TEXT NOT NULL,
                emote_id TEXT NOT NULL,
                provider TEXT NOT NULL,
                channel_id TEXT NOT NULL,
                account_id INTEGER NOT NULL DEFAULT 0,
                use_count INTEGER DEFAULT 1,
                last_used_at INTEGER,
                UNIQUE(emote_code, provider, channel_id, account_id)
            )
        )")) {
            qCritical() << "Migration v3: Failed to create emote_usage table:" << query.lastError().text();
            return false;
        }

        // emote_favorites table
        if (!query.exec(R"(
            CREATE TABLE IF NOT EXISTS emote_favorites (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                emote_code TEXT NOT NULL,
                emote_id TEXT NOT NULL,
                provider TEXT NOT NULL,
                sort_order INTEGER DEFAULT 0,
                created_at INTEGER,
                UNIQUE(emote_code, provider)
            )
        )")) {
            qCritical() << "Migration v3: Failed to create emote_favorites table:" << query.lastError().text();
            return false;
        }

        // Create indexes
        query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_channel_account ON emote_usage(channel_id, account_id)");
        query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_count ON emote_usage(use_count DESC)");
        query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_recent ON emote_usage(last_used_at DESC)");

        qInfo() << "Migration to version 3 complete";
    }

    // Migration to version 4: Fix emote_usage table to include account_id
    if (currentVersion < 4) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 4";

        // Drop and recreate emote_usage table with correct schema
        query.exec("DROP TABLE IF EXISTS emote_usage");
        query.exec("DROP INDEX IF EXISTS idx_emote_usage_channel");
        query.exec("DROP INDEX IF EXISTS idx_emote_usage_channel_account");
        query.exec("DROP INDEX IF EXISTS idx_emote_usage_count");
        query.exec("DROP INDEX IF EXISTS idx_emote_usage_recent");

        if (!query.exec(R"(
            CREATE TABLE emote_usage (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                emote_code TEXT NOT NULL,
                emote_id TEXT NOT NULL,
                provider TEXT NOT NULL,
                channel_id TEXT NOT NULL,
                account_id INTEGER NOT NULL DEFAULT 0,
                use_count INTEGER DEFAULT 1,
                last_used_at INTEGER,
                UNIQUE(emote_code, provider, channel_id, account_id)
            )
        )")) {
            qCritical() << "Migration v4: Failed to create emote_usage table:" << query.lastError().text();
            return false;
        }

        // Create indexes
        query.exec("CREATE INDEX idx_emote_usage_channel_account ON emote_usage(channel_id, account_id)");
        query.exec("CREATE INDEX idx_emote_usage_count ON emote_usage(use_count DESC)");
        query.exec("CREATE INDEX idx_emote_usage_recent ON emote_usage(last_used_at DESC)");

        qInfo() << "Migration to version 4 complete";
    }

    // Migration to version 5: Add kick_channel_cache table
    if (currentVersion < 5) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 5";

        if (!query.exec(R"(
            CREATE TABLE IF NOT EXISTS kick_channel_cache (
                channel_name TEXT PRIMARY KEY,
                chatroom_id TEXT NOT NULL,
                channel_id TEXT NOT NULL,
                broadcaster_user_id TEXT NOT NULL,
                cached_at INTEGER DEFAULT (strftime('%s', 'now'))
            )
        )")) {
            qCritical() << "Migration v5: Failed to create kick_channel_cache table:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 5 complete";
    }

    // Migration to version 6: Add sidebar_order column to channels table
    if (currentVersion < 6) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 6";

        if (!query.exec("ALTER TABLE channels ADD COLUMN sidebar_order INTEGER DEFAULT 0")) {
            qCritical() << "Migration v6: Failed to add sidebar_order column:" << query.lastError().text();
            return false;
        }

        // Initialize sidebar_order to match tab_order for existing channels
        if (!query.exec("UPDATE channels SET sidebar_order = tab_order")) {
            qCritical() << "Migration v6: Failed to initialize sidebar_order:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 6 complete";
    }

    // Migration to version 7: Separate tabs table from channels table
    // - Create tabs table with split_tree JSON
    // - Migrate open channels to tabs
    // - Remove tab-specific columns from channels (is_open, tab_order, account_id)
    // - Change channels UNIQUE constraint to (platform, channel_id)
    if (currentVersion < 7) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 7";


        // Create tabs table
        if (!query.exec(R"(
            CREATE TABLE IF NOT EXISTS tabs (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                tab_order INTEGER NOT NULL,
                split_tree TEXT NOT NULL,
                created_at INTEGER DEFAULT (strftime('%s', 'now'))
            )
        )")) {
            qCritical() << "Migration v7: Failed to create tabs table:" << query.lastError().text();
            return false;
        }

        // Migrate open channels to tabs
        // Query open channels ordered by tab_order
        QSqlQuery selectQuery(m_db);
        selectQuery.prepare("SELECT platform, channel_id, account_id, tab_order FROM channels WHERE is_open = 1 ORDER BY tab_order");
        if (!selectQuery.exec()) {
            qCritical() << "Migration v7: Failed to query open channels:" << selectQuery.lastError().text();
            return false;
        }

        // Create a tab for each open channel
        QSqlQuery insertQuery(m_db);
        while (selectQuery.next()) {
            QString platform = selectQuery.value(0).toString();
            QString channelId = selectQuery.value(1).toString();
            int accountId = selectQuery.value(2).toInt();
            int tabOrder = selectQuery.value(3).toInt();

            // Convert platform string to int
            int platformInt = 0;
            if (platform.compare("twitch", Qt::CaseInsensitive) == 0) platformInt = 0;
            else if (platform.compare("kick", Qt::CaseInsensitive) == 0) platformInt = 1;
            else if (platform.compare("youtube", Qt::CaseInsensitive) == 0) platformInt = 2;

            // Build a simple leaf split_tree JSON
            QString splitTreeJson = QString(R"({"version":1,"rootId":"%1","nodes":[{"id":"%1","type":"leaf","platform":%2,"channelId":"%3","accountId":%4}]})")
                .arg(QUuid::createUuid().toString(QUuid::WithoutBraces))
                .arg(platformInt)
                .arg(channelId)
                .arg(accountId);

            insertQuery.prepare("INSERT INTO tabs (tab_order, split_tree) VALUES (?, ?)");
            insertQuery.addBindValue(tabOrder);
            insertQuery.addBindValue(splitTreeJson);

            if (!insertQuery.exec()) {
                qCritical() << "Migration v7: Failed to insert tab:" << insertQuery.lastError().text();
                return false;
            }
        }

        // Recreate channels table without tab-specific columns
        // and with new UNIQUE constraint (platform, channel_id)
        if (!query.exec(R"(
            CREATE TABLE channels_new (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                platform TEXT NOT NULL,
                channel_id TEXT NOT NULL,
                name TEXT NOT NULL,
                display_name TEXT,
                is_live INTEGER DEFAULT 0,
                viewer_count INTEGER DEFAULT 0,
                game_name TEXT,
                stream_title TEXT,
                profile_image_url TEXT,
                is_favorite INTEGER DEFAULT 0,
                sidebar_order INTEGER DEFAULT 0,
                created_at INTEGER DEFAULT (strftime('%s', 'now')),
                updated_at INTEGER DEFAULT (strftime('%s', 'now')),
                UNIQUE(platform, channel_id)
            )
        )")) {
            qCritical() << "Migration v7: Failed to create new channels table:" << query.lastError().text();
            return false;
        }

        // Copy distinct channels (deduplicate by platform, channel_id)
        // Take the one with lowest id in case of duplicates
        if (!query.exec(R"(
            INSERT INTO channels_new (id, platform, channel_id, name, display_name, is_live,
                viewer_count, game_name, stream_title, profile_image_url, is_favorite,
                sidebar_order, created_at, updated_at)
            SELECT MIN(id), platform, channel_id, name, display_name, MAX(is_live),
                MAX(viewer_count), game_name, stream_title, profile_image_url, MAX(is_favorite),
                MIN(sidebar_order), MIN(created_at), MAX(updated_at)
            FROM channels
            GROUP BY platform, channel_id
        )")) {
            qCritical() << "Migration v7: Failed to copy channels data:" << query.lastError().text();
            return false;
        }

        // Reattach history before deduplicating channels shared by multiple accounts.
        if (!query.exec(R"(
            UPDATE messages SET channel_id = (
                SELECT canonical.id FROM channels original
                JOIN channels_new canonical ON canonical.platform = original.platform
                    AND canonical.channel_id = original.channel_id
                WHERE original.id = messages.channel_id
            ) WHERE channel_id IN (SELECT id FROM channels)
        )")) {
            qCritical() << "Migration v7: Failed to preserve channel history:" << query.lastError().text();
            return false;
        }

        if (!query.exec("DROP TABLE channels")) {
            qCritical() << "Migration v7: Failed to drop old channels table:" << query.lastError().text();
            return false;
        }

        // Rename new table
        if (!query.exec("ALTER TABLE channels_new RENAME TO channels")) {
            qCritical() << "Migration v7: Failed to rename channels table:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 7 complete";
    }

    // Migration to version 8: Add is_hidden column to tabs table
    if (currentVersion < 8) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 8";

        if (!query.exec("ALTER TABLE tabs ADD COLUMN is_hidden INTEGER DEFAULT 0")) {
            qCritical() << "Migration v8: Failed to add is_hidden column:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 8 complete";
    }

    // Migration to version 9: Add custom_name column to tabs table
    if (currentVersion < 9) {
        qInfo() << "Migrating database from version" << currentVersion << "to version 9";

        if (!query.exec("ALTER TABLE tabs ADD COLUMN custom_name TEXT DEFAULT ''")) {
            qCritical() << "Migration v9: Failed to add custom_name column:" << query.lastError().text();
            return false;
        }

        qInfo() << "Migration to version 9 complete";
    }

    if (currentVersion < 10) {
        if (!query.exec("ALTER TABLE kick_channel_cache ADD COLUMN subscriber_badges TEXT")) {
            qCritical() << "Migration v10: Failed to add cached Kick badges:" << query.lastError().text();
            return false;
        }
    }

    if (currentVersion < CURRENT_SCHEMA_VERSION) {
        setSchemaVersion(CURRENT_SCHEMA_VERSION);
    }

    return true;
}
