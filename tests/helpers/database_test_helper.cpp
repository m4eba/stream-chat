#include "database_test_helper.h"
#include "database/database.h"
#include <QTemporaryFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QDebug>

DatabaseTestHelper::DatabaseTestHelper()
    : m_tempFile(nullptr), m_initialized(false) {
}

DatabaseTestHelper::~DatabaseTestHelper() {
    cleanup();
}

void DatabaseTestHelper::initialize() {
    if (m_initialized) {
        return;
    }

    // Create temporary database file
    m_tempFile = new QTemporaryFile();
    if (!m_tempFile->open()) {
        qWarning() << "Failed to create temp database file:" << m_tempFile->errorString();
        return;
    }

    m_dbPath = m_tempFile->fileName();
    m_tempFile->close();

    if (!Database::instance()->initialize(m_dbPath)) {
        qFatal("Failed to initialize temporary test database");
    }

    m_initialized = true;
}

void DatabaseTestHelper::reset() {
    if (!m_initialized) {
        return;
    }

    auto& connection = Database::instance()->db();
    if (!connection.transaction()) qFatal("Failed to start test database reset");
    QSqlQuery query(connection);
    for (const auto* table : {"messages", "tabs", "emote_usage", "emote_favorites",
                              "channels", "accounts", "emotes", "kick_channel_cache", "settings"}) {
        if (!query.exec(QString("DELETE FROM %1").arg(table)))
            qFatal("Failed to reset test database");
    }
    if (!connection.commit()) qFatal("Failed to commit test database reset");
}

Database* DatabaseTestHelper::db() const {
    return Database::instance();
}

void DatabaseTestHelper::cleanup() {
    if (m_tempFile) {
        Database::instance()->close();
        m_tempFile->remove();
        delete m_tempFile;
        m_tempFile = nullptr;
    }
    m_initialized = false;
}
