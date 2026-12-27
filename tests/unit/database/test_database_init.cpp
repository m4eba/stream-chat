#include <QtTest/QtTest>
#include <QSqlQuery>
#include <QFileInfo>
#include "database/database.h"
#include "helpers/database_test_helper.h"

class TestDatabaseInit : public QObject {
    Q_OBJECT
    DatabaseTestHelper database;
private slots:
    void init() { database.initialize(); }
    void cleanup() { database.cleanup(); }
    void freshSchema() {
        auto* db = Database::instance();
        QVERIFY(db->isOpen());
#ifndef Q_OS_WIN  // No group or others there: the access rules of the folder protect it
        const auto permissions = QFileInfo(database.dbPath()).permissions();
        QVERIFY(!(permissions & (QFileDevice::ReadOther | QFileDevice::WriteOther |
                                  QFileDevice::ReadGroup | QFileDevice::WriteGroup)));
#endif
        for (const auto* table : {"accounts", "channels", "messages", "tabs", "kick_channel_cache"})
            QVERIFY2(db->db().tables().contains(table), table);
        QSqlQuery query(db->db());
        QVERIFY(query.exec("SELECT version FROM schema_version ORDER BY version DESC LIMIT 1"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 10);
        QVERIFY(query.exec("PRAGMA foreign_keys"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 1);
    }
    void reopenPreservesData() {
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("INSERT INTO kick_channel_cache (channel_name, chatroom_id, channel_id, broadcaster_user_id) VALUES ('example', '668', '123', '456')"));
        query.finish();
        Database::instance()->close();
        QVERIFY(Database::instance()->initialize(database.dbPath()));
        QSqlQuery restored(Database::instance()->db());
        QVERIFY(restored.exec("SELECT chatroom_id FROM kick_channel_cache WHERE channel_name = 'example'"));
        QVERIFY(restored.next());
        QCOMPARE(restored.value(0).toString(), QString("668"));
    }
    void upgradesOldKickCacheWithoutLosingIdentifiers() {
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("ALTER TABLE kick_channel_cache DROP COLUMN subscriber_badges"));
        QVERIFY(query.exec("DELETE FROM schema_version"));
        QVERIFY(query.exec("INSERT INTO schema_version VALUES (9)"));
        QVERIFY(query.exec("INSERT INTO kick_channel_cache (channel_name, chatroom_id, channel_id, broadcaster_user_id) VALUES ('example', '668', '123', '456')"));
        query.finish();
        QVERIFY(Database::instance()->initialize(database.dbPath()));
        QSqlQuery restored(Database::instance()->db());
        QVERIFY(restored.exec("SELECT chatroom_id, channel_id, broadcaster_user_id, subscriber_badges FROM kick_channel_cache WHERE channel_name = 'example'"));
        QVERIFY(restored.next());
        QCOMPARE(restored.value(0).toString(), QString("668"));
        QCOMPARE(restored.value(1).toString(), QString("123"));
        QCOMPARE(restored.value(2).toString(), QString("456"));
        QVERIFY(restored.value(3).isNull());
    }
    void keepsUsedEmotesOfKickChannels() {
        QSqlQuery query(Database::instance()->db());
        QVERIFY(query.exec("INSERT INTO accounts (id, platform, user_id, username) VALUES (1, 'kick', '5', 'a'), (2, 'twitch', '6', 'b')"));
        QVERIFY(query.exec("INSERT INTO channels (platform, channel_id, name) VALUES ('kick', '668', 'example')"));
        QVERIFY(query.exec("INSERT INTO emote_usage (emote_code, emote_id, provider, channel_id, account_id) VALUES "
                           "('A', '1', '7tv', '668', 1), ('B', '2', '7tv', '668', 1), ('B', '2', '7tv', 'example', 1), "
                           "('A', '1', '7tv', '668', 2)"));
        QVERIFY(Database::instance()->initialize(database.dbPath()));
        QSqlQuery used(Database::instance()->db());
        QVERIFY(used.exec("SELECT group_concat(emote_code || account_id, ' ') FROM "
                          "(SELECT * FROM emote_usage WHERE channel_id = 'example' ORDER BY emote_code)"));
        QVERIFY(used.next());
        QCOMPARE(used.value(0).toString(), QString("A1 B1"));
        QVERIFY(used.exec("SELECT 1 FROM emote_usage WHERE channel_id = '668' AND account_id = 2"));
        QVERIFY(used.next());
    }
    void refusesFutureSchema() {
        {
            QSqlQuery query(Database::instance()->db());
            QVERIFY(query.exec("INSERT INTO schema_version VALUES (999)"));
        }
        QVERIFY(!Database::instance()->initialize(database.dbPath()));
        QVERIFY(!Database::instance()->isOpen());
    }
};
QTEST_GUILESS_MAIN(TestDatabaseInit)
#include "test_database_init.moc"
