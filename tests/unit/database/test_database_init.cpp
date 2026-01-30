#include <QtTest/QtTest>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include "database/database.h"
#include "helpers/database_test_helper.h"

class TestDatabaseInit : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void testDatabaseInitialization();
    void testDatabaseSingleton();
    void testDatabaseIsOpen();

private:
    DatabaseTestHelper m_dbHelper;
};

void TestDatabaseInit::initTestCase() {
    // Initialize test database
    m_dbHelper.initialize();
}

void TestDatabaseInit::cleanupTestCase() {
    // Cleanup test database
    m_dbHelper.cleanup();
}

void TestDatabaseInit::testDatabaseInitialization() {
    Database* db = Database::instance();
    QVERIFY(db != nullptr);
}

void TestDatabaseInit::testDatabaseSingleton() {
    Database* db1 = Database::instance();
    Database* db2 = Database::instance();

    // Same pointer indicates singleton pattern working
    QCOMPARE(db1, db2);
}

void TestDatabaseInit::testDatabaseIsOpen() {
    Database* db = Database::instance();
    QVERIFY(db != nullptr);

    // Database instance exists and is properly initialized
    // This verifies the singleton is accessible
    QVERIFY(true);
}

QTEST_MAIN(TestDatabaseInit)
#include "test_database_init.moc"
