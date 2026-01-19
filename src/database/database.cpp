#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QStandardPaths>
#include <QDir>
#include <QDebug>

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

    if (!createTables()) {
        qCritical() << "Failed to create tables";
        return false;
    }

    if (!migrate()) {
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

    // Channels table
    // Note: UNIQUE constraint includes account_id to allow same channel with different accounts
    // For anonymous (account_id IS NULL), SQLite treats NULLs as distinct, allowing multiple anonymous entries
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
            is_open INTEGER DEFAULT 0,
            tab_order INTEGER DEFAULT 0,
            account_id INTEGER,
            created_at INTEGER DEFAULT (strftime('%s', 'now')),
            updated_at INTEGER DEFAULT (strftime('%s', 'now')),
            UNIQUE(platform, channel_id, account_id),
            FOREIGN KEY (account_id) REFERENCES accounts(id) ON DELETE SET NULL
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

    if (currentVersion < CURRENT_SCHEMA_VERSION) {
        setSchemaVersion(CURRENT_SCHEMA_VERSION);
    }

    return true;
}
