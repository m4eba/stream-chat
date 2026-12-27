#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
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
        QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        QDir().mkpath(dataDir);
        dbPath = dataDir + "/streamchat.db";
    }

    close();
    if (!m_db.isValid()) m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(dbPath);

    if (!m_db.open()) {
        qCritical() << "Failed to open database:" << m_db.lastError().text();
        return false;
    }

    if (dbPath != ":memory:" &&
        !QFile::setPermissions(dbPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        qCritical() << "Cannot restrict database file permissions";
        close();
        return false;
    }

    // Enable foreign keys
    QSqlQuery query(m_db);
    query.exec("PRAGMA foreign_keys = ON");

    const int version = schemaVersion();
    if (version > CURRENT_SCHEMA_VERSION) {
        qCritical() << "Database was created by a newer application version";
        close();
        return false;
    }
    if (version != 0 && !migrate()) {
        close();
        return false;
    }
    if (!createTables()) {
        close();
        return false;
    }
    if (version == 0) setSchemaVersion(CURRENT_SCHEMA_VERSION);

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

    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS kick_channel_cache (
            channel_name TEXT PRIMARY KEY,
            chatroom_id TEXT NOT NULL,
            channel_id TEXT NOT NULL,
            broadcaster_user_id TEXT NOT NULL,
            cached_at INTEGER DEFAULT (strftime('%s', 'now')),
            subscriber_badges TEXT
        )
    )")) {
        qCritical() << "Failed to create Kick channel cache:" << query.lastError().text();
        return false;
    }

    // Logins of kick.com, which are not the OAuth tokens. A table of its own needs no new schema version
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS kick_sessions (
            account_id INTEGER PRIMARY KEY REFERENCES accounts(id) ON DELETE CASCADE,
            token TEXT NOT NULL
        )
    )")) {
        qCritical() << "Failed to create Kick sessions table:" << query.lastError().text();
        return false;
    }

    // Used emotes of Kick channels were stored by the channel's ID instead of its name
    if (!query.exec(R"(
        UPDATE OR IGNORE emote_usage SET channel_id = (
            SELECT name FROM channels WHERE platform = 'kick' AND channels.channel_id = emote_usage.channel_id)
        WHERE account_id IN (SELECT id FROM accounts WHERE platform = 'kick')
          AND channel_id IN (SELECT channel_id FROM channels WHERE platform = 'kick' AND name != '')
    )")) {
        qWarning() << "Failed to keep the used emotes of Kick channels:" << query.lastError().text();
    }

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
