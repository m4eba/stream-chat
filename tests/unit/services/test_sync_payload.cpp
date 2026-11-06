#include <QtTest/QtTest>
#include <QJsonDocument>
#include "services/sync_manager.h"

class TestSyncPayload : public QObject {
    Q_OBJECT
    QByteArray encode(const QJsonObject& object, const QByteArray& key = QByteArray(32, 'k')) {
        auto data = QJsonDocument(object).toJson(QJsonDocument::Compact);
        for (qsizetype i = 0; i < data.size(); ++i) data[i] = data[i] ^ key[i % key.size()];
        return key.toBase64() + '|' + data.toBase64();
    }
    QJsonObject payload() {
        return {{"version", 1}, {"expires", QDateTime::currentSecsSinceEpoch() + 300},
                {"accounts", QJsonArray{}}, {"channels", QJsonArray{}}};
    }
private slots:
    void legacyRoundTrip() {
        auto json = payload();
        json["channels"] = QJsonArray{QJsonObject{{"platform", "kick"}, {"channelId", "668"},
            {"name", "example"}, {"displayName", "Example"}, {"favorite", true}}};
        const auto parsed = SyncManager::parseSyncPayload(encode(json));
        QVERIFY(parsed.isValid());
        QVERIFY(!parsed.isExpired());
        QCOMPARE(parsed.channels.size(), 1);
        QCOMPARE(parsed.channels.first().platform, PlatformType::Kick);
        QVERIFY(parsed.channels.first().isFavorite);
    }
    void rejectsMalformedPayloads_data() {
        QTest::addColumn<QString>("mutation");
        for (auto name : {"version", "expiry", "future", "accounts", "channels", "platform", "account"})
            QTest::newRow(name) << QString(name);
    }
    void rejectsMalformedPayloads() {
        QFETCH(QString, mutation);
        auto json = payload();
        if (mutation == "version") json["version"] = 99;
        if (mutation == "expiry") json.remove("expires");
        if (mutation == "future") json["expires"] = QDateTime::currentSecsSinceEpoch() + 3600;
        if (mutation == "accounts") json["accounts"] = "wrong-type";
        if (mutation == "channels") json["channels"] = QJsonArray{12};
        if (mutation == "platform") json["channels"] = QJsonArray{QJsonObject{{"platform", "unknown"}, {"channelId", "1"}, {"name", "example"}}};
        if (mutation == "account") json["accounts"] = QJsonArray{QJsonObject{{"platform", "kick"}}};
        QVERIFY(!SyncManager::parseSyncPayload(encode(json)).isValid());
    }
    void rejectsBadEncodingAndKeys() {
        for (const QByteArray data : {QByteArray(), QByteArray("not-a-code"), QByteArray("***|***"),
                                      encode(payload(), QByteArray(1, 'k')), QByteArray(512 * 1024 + 1, 'a')})
            QVERIFY(!SyncManager::parseSyncPayload(data).isValid());
    }
    void expiredPayloadCannotBeUsed() {
        auto json = payload();
        json["expires"] = QDateTime::currentSecsSinceEpoch() - 1;
        const auto parsed = SyncManager::parseSyncPayload(encode(json));
        QVERIFY(parsed.isExpired());
        QVERIFY(SyncPayload{}.isExpired());
    }
};
QTEST_GUILESS_MAIN(TestSyncPayload)
#include "test_sync_payload.moc"
