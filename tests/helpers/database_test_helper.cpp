#include "database_test_helper.h"
#include "database/database.h"
#include <QTemporaryFile>
#include <QSqlDatabase>
#include <QSqlError>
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

    // Initialize Database singleton with test path
    // This is a bit tricky since Database::instance() manages its own lifecycle
    // For testing, we'd override the database path before initialization
    // or use a test-specific database initialization method

    m_initialized = true;
}

void DatabaseTestHelper::reset() {
    if (!m_initialized) {
        return;
    }

    // Clear all tables
    Database* db = Database::instance();
    if (db) {
        // Drop and recreate tables
        // This would use existing schema initialization code
    }
}

void DatabaseTestHelper::seedTestData() {
    if (!m_initialized) {
        return;
    }

    // Add test accounts, channels, messages, etc.
    // This would populate the database with known test data
}

Database* DatabaseTestHelper::db() const {
    return Database::instance();
}

void DatabaseTestHelper::cleanup() {
    if (m_tempFile) {
        m_tempFile->remove();
        delete m_tempFile;
        m_tempFile = nullptr;
    }
    m_initialized = false;
}
