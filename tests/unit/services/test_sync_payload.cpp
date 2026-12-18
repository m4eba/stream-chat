#include <QtTest/QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include "services/sync_payload.h"

class TestSyncPayload : public QObject {
    Q_OBJECT
    static QByteArray encode(const QJsonObject& object) {
        return qCompress(QJsonDocument(object).toJson(QJsonDocument::Compact));
    }
    static QJsonObject json() {
        return {{"version", 1}, {"expires", QDateTime::currentSecsSinceEpoch() + SyncPayload::VALID_SECS},
                {"accounts", QJsonArray{}}, {"channels", QJsonArray{}}};
    }
    static QByteArray randomData(int size) {
        QByteArray data(size, Qt::Uninitialized);
        for (char& byte : data) byte = char(QRandomGenerator::global()->bounded(256));
        return data;
    }
private slots:
    void roundTrip() {
        SyncPayload payload;
        payload.expiresAt = QDateTime::currentDateTime().addSecs(60);
        const auto tokenExpiry = QDateTime::fromSecsSinceEpoch(1900000000);
        payload.accounts.append({PlatformType::Twitch, "1", "user", "User", "access", "refresh", tokenExpiry});
        payload.channels.append({PlatformType::Kick, "668", "example", "Exämple", QUrl("https://example.com/a.webp"), true});

        const auto parsed = SyncPayload::fromData(payload.toData());
        QVERIFY(parsed.isValid() && !parsed.isExpired());
        QCOMPARE(parsed.accounts.size(), 1);
        QCOMPARE(parsed.accounts.first().accessToken, "access");
        QCOMPARE(parsed.accounts.first().refreshToken, "refresh");
        QCOMPARE(parsed.accounts.first().expiresAt, tokenExpiry);
        QCOMPARE(parsed.channels.size(), 1);
        QCOMPARE(parsed.channels.first().platform, PlatformType::Kick);
        QCOMPARE(parsed.channels.first().displayName, "Exämple");
        QCOMPARE(parsed.channels.first().profileImageUrl, QUrl("https://example.com/a.webp"));
        QVERIFY(parsed.channels.first().isFavorite);
    }
    void rejectsMalformedPayloads_data() {
        QTest::addColumn<QString>("mutation");
        for (auto name : {"version", "expiry", "future", "accounts", "channels", "platform", "account"})
            QTest::newRow(name) << QString(name);
    }
    void rejectsMalformedPayloads() {
        QFETCH(QString, mutation);
        auto object = json();
        QVERIFY(SyncPayload::fromData(encode(object)).isValid());
        if (mutation == "version") object["version"] = 99;
        if (mutation == "expiry") object.remove("expires");
        if (mutation == "future") object["expires"] = QDateTime::currentSecsSinceEpoch() + 3600;
        if (mutation == "accounts") object["accounts"] = "wrong-type";
        if (mutation == "channels") object["channels"] = QJsonArray{12};
        if (mutation == "platform") object["channels"] = QJsonArray{QJsonObject{{"platform", "unknown"}, {"channelId", "1"}, {"name", "example"}}};
        if (mutation == "account") object["accounts"] = QJsonArray{QJsonObject{{"platform", "kick"}}};
        QVERIFY(!SyncPayload::fromData(encode(object)).isValid());
    }
    void rejectsOtherData() {
        for (const QByteArray& data : {QByteArray(), QByteArray("not-a-code"), QByteArray(64 * 1024 + 1, 'a')})
            QVERIFY(!SyncPayload::fromData(data).isValid());
    }
    void acceptsAPhoneClockThatIsALittleBehind() {
        auto object = json();
        object["expires"] = QDateTime::currentSecsSinceEpoch() + SyncPayload::VALID_SECS + 30;
        QVERIFY(SyncPayload::fromData(encode(object)).isValid());
    }
    void expiredPayloadCannotBeUsed() {
        auto object = json();
        object["expires"] = QDateTime::currentSecsSinceEpoch() - 1;
        QVERIFY(SyncPayload::fromData(encode(object)).isExpired());
        QVERIFY(SyncPayload{}.isExpired());
    }
    void readsCodesInAnyOrder() {
        const QByteArray data = randomData(3000);
        QStringList codes = splitIntoSyncCodes(data);
        QVERIFY(codes.size() > 2);
        std::reverse(codes.begin(), codes.end());

        SyncCodeReader reader;
        for (qsizetype i = 0; i < codes.size(); ++i) {
            QVERIFY(!reader.isComplete());
            QVERIFY(reader.add(codes[i]));
            QVERIFY(reader.add(codes[i]));  // Seen again before the next one
            QCOMPARE(reader.received(), int(i) + 1);
        }
        QVERIFY(reader.isComplete());
        QCOMPARE(reader.data(), data);
    }
    void startsOverWithNewCodes() {
        const QByteArray data = randomData(800);
        const auto old = splitIntoSyncCodes(randomData(800));
        auto codes = splitIntoSyncCodes(data);
        while (codes[0].section(':', 1, 1) == old[0].section(':', 1, 1)) codes = splitIntoSyncCodes(data);

        SyncCodeReader reader;
        reader.add(old[0]);
        for (const auto& code : codes) reader.add(code);
        QCOMPARE(reader.data(), data);
    }
    void ignoresOtherCodes() {
        SyncCodeReader reader;
        for (auto code : {"", "https://example.com", "SCSYNC:12ab:0:2:QUJD", "SCSYNC:12ab:3:2:QUJD",
                          "SCSYNC:12ab:1:999:QUJD", "SCSYNC:12ab:1:2:Q U"})
            QVERIFY2(!reader.add(code), code);
        QCOMPARE(reader.total(), 0);
        QVERIFY(reader.data().isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestSyncPayload)
#include "test_sync_payload.moc"
