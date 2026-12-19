#include <QtTest/QtTest>
#include "core/models/message_query.h"

class TestMessageQuery : public QObject {
    Q_OBJECT

    const QDateTime m_now{QDate(2026, 3, 10), QTime(12, 0)};
    static QDateTime day(int month, int day, int hour = 0, int minute = 0) {
        return QDateTime(QDate(2026, month, day), QTime(hour, minute));
    }

private slots:
    void parsesWordsAndFilters() {
        const MessageQuery query("  loud \"two words\" from:@Anna FROM:*bob* in:#alpha in:kick/bravo "
                                 "mentions:@cleo after:2026-03-01 before:\"2026-03-02 14:30\" during:today http://x:y ");
        QCOMPARE(query.words, QStringList({"loud", "two words", "http://x:y"}));
        QCOMPARE(query.users, QStringList({"Anna", "*bob*"}));
        QCOMPARE(query.channels, QStringList({"alpha", "kick/bravo"}));
        QCOMPARE(query.mentions, QStringList({"cleo"}));
        QCOMPARE(query.after, QString("2026-03-01"));
        QCOMPARE(query.before, QString("2026-03-02 14:30"));
        QCOMPARE(query.during, QString("today"));
        QVERIFY(query.invalidDate().isEmpty());
    }
    void unfinishedInput() {
        for (const QString input : {"", "  ", "from:", "from: in:", "\"", "\"\"", "in:#", "from:@"})
            QVERIFY2(MessageQuery(input).isBlank(), qPrintable(input));
        QCOMPARE(MessageQuery("from: anna").users, QStringList({"anna"}));
        QCOMPARE(MessageQuery("from: in:alpha").channels, QStringList({"alpha"}));
        QCOMPARE(MessageQuery("\"not closed").words, QStringList({"not closed"}));
        QCOMPARE(MessageQuery("24\" screen").words, QStringList({"24\"", "screen"}));
        QCOMPARE(MessageQuery("\"from:anna\"").words, QStringList({"from:anna"}));
        QCOMPARE(MessageQuery("after:someday").invalidDate(), QString("someday"));
    }
    void tokenPositions() {
        const auto tokens = MessageQuery::tokens("a from:\"b c\" in: ");
        QCOMPARE(tokens.size(), 3);
        QCOMPARE(tokens[1].start, 2);
        QCOMPARE(tokens[1].end, 12);
        QCOMPARE(tokens[2].key, QString("in"));
        QCOMPARE(tokens[2].end, 17);  // Up to where the value will be typed
    }
    void withFilterReplacesTheOldValues() {
        const MessageQuery query("hello from:anna in:alpha from: bob");
        QCOMPARE(query.withModifier("from", "cleo").input, QString("hello in:alpha from:cleo"));
        QCOMPARE(query.withModifier("from", "two words").users, QStringList({"two words"}));
        // Without a closing quote the new modifier would become part of the phrase
        QCOMPARE(MessageQuery("\"hello").withModifier("from", "anna").input, QString("\"hello\" from:anna"));
        QCOMPARE(MessageQuery("\"hello\"").withModifier("from", "anna").input, QString("\"hello\" from:anna"));
    }
    void keyRoundTrip() {
        const MessageQuery query(QString::fromUtf8("hello: \"wörld\" 🎉 a/b+c from:xQc in:alpha during:7d"));
        const auto key = query.toKey();
        QVERIFY(key.isQuery());
        QVERIFY(!key.channelId.contains(':'));  // Detached windows save keys as "platform:channel:account"
        QCOMPARE(MessageQuery::fromKey(key).input, query.input);
        QCOMPARE(MessageQuery::fromKey(key).toKey(), key);
    }
    void filtersKeepTheirKind() {
        const MessageQuery query("pog from:anna", MessageQuery::Kind::Filter);
        QVERIFY(query.toKey().isFilter() && query.toKey().isQuery());
        QVERIFY(query.toKey() != MessageQuery(query.input).toKey());
        QVERIFY(!MessageQuery(query.input).toKey().isFilter());
        QCOMPARE(MessageQuery::fromKey(query.toKey()).kind, MessageQuery::Kind::Filter);
        QCOMPARE(MessageQuery::fromKey(query.toKey()).input, query.input);
        QCOMPARE(query.withModifier("from", "bob").kind, MessageQuery::Kind::Filter);
        QCOMPARE(MessageQuery({}, MessageQuery::Kind::Filter).title(), QString("All open chats"));
    }
    void channelsAreNotSearches() {
        QVERIFY(!ConnectionKey({PlatformType::Twitch, "search", 0}).isQuery());
        QVERIFY(MessageQuery::fromKey({PlatformType::Twitch, "xqc", 0}).isBlank());
        QVERIFY(MessageQuery::fromKey({PlatformType::Twitch, "@search/%%%", 0}).isBlank());
    }
    void titles() {
        QCOMPARE(MessageQuery().title(), QString("Search"));
        QCOMPARE(MessageQuery("from:xqc").title(), QString("@xqc"));
        const MessageQuery query("in:alpha a rather long text from:xqc");
        QCOMPARE(query.title(), QString("@xqc a rather long text in:alpha"));
        QVERIFY(query.shortTitle().size() <= 20);
        QVERIFY(query.shortTitle().endsWith(QChar(0x2026)));
    }
    void periods_data() {
        QTest::addColumn<QDateTime>("start");
        QTest::addColumn<QDateTime>("end");
        QTest::newRow("today") << day(3, 10) << day(3, 11);
        QTest::newRow("Yesterday") << day(3, 9) << day(3, 10);
        QTest::newRow("6h") << day(3, 10, 6) << m_now;
        QTest::newRow("7d") << day(3, 3, 12) << m_now;
        QTest::newRow("1w") << day(3, 3, 12) << m_now;
        QTest::newRow("2026") << day(1, 1) << QDateTime(QDate(2027, 1, 1), QTime(0, 0));
        QTest::newRow("2026-02") << day(2, 1) << day(3, 1);
        QTest::newRow("2026-2-5") << day(2, 5) << day(2, 6);
        QTest::newRow("2026-02-05T14:30") << day(2, 5, 14, 30) << day(2, 5, 14, 31);
        for (const char* invalid : {"2026-13", "2026-02-30", "d", "soon", "20260", "2026-02-05T14"})
            QTest::newRow(invalid) << QDateTime() << QDateTime();
    }
    void periods() {
        QFETCH(QDateTime, start);
        QFETCH(QDateTime, end);
        const auto period = MessageQuery::parsePeriod(QTest::currentDataTag(), m_now);
        QCOMPARE(period.has_value(), start.isValid());
        if (period) QCOMPARE(*period, MessageQuery::Period(start, end));
    }
    void boundsCombineAllDates() {
        QVERIFY(!MessageQuery("x").bounds(m_now).first.isValid());
        QVERIFY(!MessageQuery("x").bounds(m_now).second.isValid());
        QCOMPARE(MessageQuery("after:7d").bounds(m_now), MessageQuery::Period(day(3, 3, 12), QDateTime()));
        QCOMPARE(MessageQuery("before:yesterday").bounds(m_now), MessageQuery::Period(QDateTime(), day(3, 9)));
        QCOMPARE(MessageQuery("during:2026-02 after:2026-02-10 before:2026-04").bounds(m_now),
                 MessageQuery::Period(day(2, 10), day(3, 1)));
    }
};
QTEST_MAIN(TestMessageQuery)
#include "test_message_query.moc"
