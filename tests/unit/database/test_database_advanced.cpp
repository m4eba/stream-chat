#include <QtTest/QtTest>
#include <QSqlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "database/database.h"
#include "helpers/database_test_helper.h"

class TestDatabaseAdvanced : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
    bool makeVersionSix() {
        QSqlQuery query(Database::instance()->db());
        return query.exec("ALTER TABLE kick_channel_cache DROP COLUMN subscriber_badges") &&
            query.exec("ALTER TABLE channels ADD COLUMN account_id INTEGER DEFAULT 0") &&
            query.exec("ALTER TABLE channels ADD COLUMN tab_order INTEGER DEFAULT 0") &&
            query.exec("ALTER TABLE channels ADD COLUMN is_open INTEGER DEFAULT 1") &&
            query.exec("DROP TABLE tabs") && query.exec("DELETE FROM schema_version") &&
            query.exec("INSERT INTO schema_version VALUES (6)") &&
            query.exec("INSERT INTO channels (id, platform, channel_id, name) VALUES (1, 'kick', '668', 'example')") &&
            query.exec("INSERT INTO messages (message_id, channel_id, user_id, username, content) VALUES ('msg', 1, '123', 'user', 'history')");
    }
private slots:
    void init() { database.initialize(); }
    void cleanup() { database.cleanup(); }
    void migratesLayoutsWithoutDeletingHistory() {
        QVERIFY(makeVersionSix());
        QVERIFY(Database::instance()->initialize(database.dbPath()));
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("SELECT content FROM messages WHERE message_id = 'msg'"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QString("history"));
        QVERIFY(query.exec("SELECT split_tree, is_hidden, custom_name FROM tabs"));
        QVERIFY(query.next());
        const auto json = QJsonDocument::fromJson(query.value(0).toByteArray()).object();
        QCOMPARE(json["nodes"].toArray().first().toObject()["platform"].toInt(), 1);
        QVERIFY(query.exec("PRAGMA foreign_key_check"));
        QVERIFY(!query.next());
        QVERIFY(query.exec("PRAGMA foreign_keys"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 1);
    }
    void mergesDuplicateChannelHistory() {
        QVERIFY(makeVersionSix());
        {
            QSqlQuery query(Database::instance()->db());
            QVERIFY(query.exec("PRAGMA foreign_keys = OFF"));
            QVERIFY(query.exec("CREATE TABLE legacy_channels AS SELECT * FROM channels"));
            QVERIFY(query.exec("DROP TABLE channels"));
            QVERIFY(query.exec("ALTER TABLE legacy_channels RENAME TO channels"));
            QVERIFY(query.exec("CREATE UNIQUE INDEX legacy_channel_ids ON channels(id)"));
            QVERIFY(query.exec("PRAGMA foreign_keys = ON"));
            QVERIFY(query.exec("INSERT INTO channels (id, platform, channel_id, name, account_id, tab_order, is_open) VALUES (2, 'kick', '668', 'example', 2, 1, 1)"));
            QVERIFY(query.exec("INSERT INTO messages (message_id, channel_id, user_id, username, content) VALUES ('second', 2, '456', 'user2', 'other history')"));
        }
        QVERIFY(Database::instance()->initialize(database.dbPath()));
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("SELECT COUNT(*) FROM messages WHERE channel_id = 1"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 2);
        QVERIFY(query.exec("PRAGMA foreign_key_check"));
        QVERIFY(!query.next());
    }
    void rollsBackFailedMigration() {
        QVERIFY(makeVersionSix());
        {
            QSqlQuery query(Database::instance()->db());
            QVERIFY(query.exec("CREATE TABLE channels_new (id INTEGER)"));
        }
        QVERIFY(!Database::instance()->initialize(database.dbPath()));
        QVERIFY(!Database::instance()->isOpen());
        auto& connection = Database::instance()->db();
        QVERIFY(connection.open());
        {
            QSqlQuery query(connection);
            QVERIFY(query.exec("SELECT version FROM schema_version"));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 6);
            QVERIFY(!connection.tables().contains("tabs"));
            QVERIFY(query.exec("SELECT COUNT(*) FROM messages"));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 1);
            QVERIFY(query.exec("DROP TABLE channels_new"));
        }
        QVERIFY(Database::instance()->initialize(database.dbPath()));
    }
};
QTEST_GUILESS_MAIN(TestDatabaseAdvanced)
#include "test_database_advanced.moc"
