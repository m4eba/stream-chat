#ifndef DATABASE_TEST_HELPER_H
#define DATABASE_TEST_HELPER_H

#include <QString>
#include <QTemporaryFile>

class Database;

/**
 * Helper class for setting up and managing test databases
 */
class DatabaseTestHelper {
public:
    DatabaseTestHelper();
    ~DatabaseTestHelper();

    /**
     * Initialize a fresh test database with schema
     */
    void initialize();

    /**
     * Reset database to clean state
     */
    void reset();

    /**
     * Seed database with test data
     */
    void seedTestData();

    /**
     * Get database instance
     */
    Database* db() const;

    /**
     * Get database file path
     */
    QString dbPath() const { return m_dbPath; }

    /**
     * Clean up and remove database file
     */
    void cleanup();

private:
    QString m_dbPath;
    QTemporaryFile* m_tempFile = nullptr;
    bool m_initialized = false;
};

#endif // DATABASE_TEST_HELPER_H
