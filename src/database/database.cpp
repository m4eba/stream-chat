#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QStandardPaths>
#include <QDir>
#include <QDebug>
#include <QUuid>

Database* Database::s_instance = nullptr;

Database* Database::instance()
{
    if (!s_instance) {
        s_instance = new Database();
    }
    return s_instance;
}

Database::Database(QObject* parent)
    : QObject(parent)
{
}

Database::~Database()
{
    close();
}

bool Database::initialize(const QString& path)
{
    QString dbPath = path;
    if (dbPath.isEmpty()) {
        QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        dbPath = dataDir + "/streamchat.db";
    }

    m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(dbPath);

    if (!m_db.open()) {
        qCritical() << "Failed to open database:" << m_db.lastError().text();
        return false;
    }

    // Enable foreign keys
    QSqlQuery query(m_db);
    query.exec("PRAGMA foreign_keys = ON");

    // Check if this is a fresh database before creating tables
    bool isFreshDatabase = (schemaVersion() == 0);

    if (!createTables()) {
        qCritical() << "Failed to create tables";
        return false;
    }

    // For fresh databases, set schema version to current since tables are created
    // with the final schema - no migrations needed
    if (isFreshDatabase) {
        setSchemaVersion(CURRENT_SCHEMA_VERSION);
        qInfo() << "Fresh database created with schema version" << CURRENT_SCHEMA_VERSION;
    } else if (!migrate()) {
        qCritical() << "Failed to migrate database";
        return false;
    }

    qInfo() << "Database initialized at:" << dbPath;
    return true;
}

void Database::close()
{
    if (m_db.isOpen()) {
        m_db.close();
    }
}

bool Database::createTables()
{
    QSqlQuery query(m_db);

    // Schema version table
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS schema_version (
            version INTEGER PRIMARY KEY
        )
    )")) {
        qCritical() << "Failed to create schema_version table:" << query.lastError().text();
        return false;
    }

    // Accounts table
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS accounts (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            platform TEXT NOT NULL,
            user_id TEXT NOT NULL,
            username TEXT NOT NULL,
            display_name TEXT,
            access_token TEXT,
            refresh_token TEXT,
            expires_at INTEGER,
            profile_image_url TEXT,
            is_active INTEGER DEFAULT 0,
            color INTEGER,
            created_at INTEGER DEFAULT (strftime('%s', 'now')),
            updated_at INTEGER DEFAULT (strftime('%s', 'now')),
            UNIQUE(platform, user_id)
        )
    )")) {
        qCritical() << "Failed to create accounts table:" << query.lastError().text();
        return false;
    }

    // Channels table - sidebar entries (one per channel, not per account)
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS channels (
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
        qCritical() << "Failed to create channels table:" << query.lastError().text();
        return false;
    }

    // Messages table (for chat logging)
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS messages (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            message_id TEXT NOT NULL,
            channel_id INTEGER NOT NULL,
            user_id TEXT,
            username TEXT,
            display_name TEXT,
            content TEXT,
            message_type TEXT,
            timestamp INTEGER,
            is_deleted INTEGER DEFAULT 0,
            raw_data TEXT,
            FOREIGN KEY (channel_id) REFERENCES channels(id) ON DELETE CASCADE
        )
    )")) {
        qCritical() << "Failed to create messages table:" << query.lastError().text();
        return false;
    }

    // Create index for message lookups
    query.exec("CREATE INDEX IF NOT EXISTS idx_messages_channel ON messages(channel_id)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_messages_timestamp ON messages(timestamp)");

    // Emotes cache table
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS emotes (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            emote_id TEXT NOT NULL,
            code TEXT NOT NULL,
            provider TEXT NOT NULL,
            channel_id TEXT,
            url_1x TEXT,
            url_2x TEXT,
            url_4x TEXT,
            is_animated INTEGER DEFAULT 0,
            is_zero_width INTEGER DEFAULT 0,
            expires_at INTEGER,
            UNIQUE(emote_id, provider, channel_id)
        )
    )")) {
        qCritical() << "Failed to create emotes table:" << query.lastError().text();
        return false;
    }

    // Settings table
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS settings (
            key TEXT PRIMARY KEY,
            value TEXT
        )
    )")) {
        qCritical() << "Failed to create settings table:" << query.lastError().text();
        return false;
    }

    // Emote usage tracking table (per channel + account)
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS emote_usage (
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
        qCritical() << "Failed to create emote_usage table:" << query.lastError().text();
        return false;
    }

    // Emote favorites table (global)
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
        qCritical() << "Failed to create emote_favorites table:" << query.lastError().text();
        return false;
    }

    // Create indexes for emote usage lookups
    query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_channel_account ON emote_usage(channel_id, account_id)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_count ON emote_usage(use_count DESC)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_emote_usage_recent ON emote_usage(last_used_at DESC)");

    // Tabs table - stores open tabs with their split tree
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS tabs (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            tab_order INTEGER NOT NULL,
            split_tree TEXT NOT NULL,
            is_hidden INTEGER DEFAULT 0,
            custom_name TEXT DEFAULT '',
            created_at INTEGER DEFAULT (strftime('%s', 'now'))
        )
    )")) {
        qCritical() << "Failed to create tabs table:" << query.lastError().text();
        return false;
    }

    return true;
}

int Database::schemaVersion()
{
    QSqlQuery query(m_db);
    query.exec("SELECT version FROM schema_version ORDER BY version DESC LIMIT 1");
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

void Database::setSchemaVersion(int version)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO schema_version (version) VALUES (?)");
    query.addBindValue(version);
    query.exec();
}

bool Database::migrate()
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
        m_db.transaction();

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
            m_db.rollback();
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
            m_db.rollback();
            return false;
        }

        // Drop old table
        if (!query.exec("DROP TABLE channels")) {
            qCritical() << "Migration v2: Failed to drop old channels table:" << query.lastError().text();
            m_db.rollback();
            return false;
        }

        // Rename new table
        if (!query.exec("ALTER TABLE channels_new RENAME TO channels")) {
            qCritical() << "Migration v2: Failed to rename channels table:" << query.lastError().text();
            m_db.rollback();
            return false;
        }

        m_db.commit();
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

        m_db.transaction();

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
            m_db.rollback();
            return false;
        }

        // Migrate open channels to tabs
        // Query open channels ordered by tab_order
        QSqlQuery selectQuery(m_db);
        selectQuery.prepare("SELECT platform, channel_id, account_id, tab_order FROM channels WHERE is_open = 1 ORDER BY tab_order");
        if (!selectQuery.exec()) {
            qCritical() << "Migration v7: Failed to query open channels:" << selectQuery.lastError().text();
            m_db.rollback();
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
            if (platform == "Twitch") platformInt = 0;
            else if (platform == "Kick") platformInt = 1;
            else if (platform == "YouTube") platformInt = 2;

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
                m_db.rollback();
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
            m_db.rollback();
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
            m_db.rollback();
            return false;
        }

        // Drop old table
        if (!query.exec("DROP TABLE channels")) {
            qCritical() << "Migration v7: Failed to drop old channels table:" << query.lastError().text();
            m_db.rollback();
            return false;
        }

        // Rename new table
        if (!query.exec("ALTER TABLE channels_new RENAME TO channels")) {
            qCritical() << "Migration v7: Failed to rename channels table:" << query.lastError().text();
            m_db.rollback();
            return false;
        }

        m_db.commit();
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

    if (currentVersion < CURRENT_SCHEMA_VERSION) {
        setSchemaVersion(CURRENT_SCHEMA_VERSION);
    }

    return true;
}
