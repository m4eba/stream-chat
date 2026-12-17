#include <QtTest/QtTest>
#include <QSet>
#include "core/color_utils.h"

using namespace ColorUtils;

// Color a translucent tint produces when painted over the chat background
static QColor tintedRow(const QColor& tint) {
    auto blend = [&tint](int base, int over) {
        return qRound(base + (over - base) * tint.alpha() / 255.0);
    };
    return QColor(blend(CHAT_BACKGROUND.red(), tint.red()),
                  blend(CHAT_BACKGROUND.green(), tint.green()),
                  blend(CHAT_BACKGROUND.blue(), tint.blue()));
}

class TestColorUtils : public QObject {
    Q_OBJECT

private slots:
    void testContrastRatio();
    void testDarkColorsBecomeReadable_data();
    void testDarkColorsBecomeReadable();
    void testReadableColorIsUnchanged();
    void testInvalidUsernameColorFallsBackToPurple();
    void testDefaultTwitchColorIsStable();
    void testDefaultTwitchColorVariesByName();
};

void TestColorUtils::testContrastRatio() {
    QVERIFY(qAbs(contrastRatio(Qt::white, Qt::black) - 21.0) < 0.001);
    QVERIFY(qAbs(contrastRatio(Qt::black, Qt::white) - 21.0) < 0.001);
    QVERIFY(qAbs(contrastRatio(Qt::red, Qt::red) - 1.0) < 0.001);
}

void TestColorUtils::testDarkColorsBecomeReadable_data() {
    QTest::addColumn<QColor>("color");

    for (const char* name : {"#0000FF", "#000080", "#191970", "#8B0000", "#B22222", "#8A2BE2",
                             "#006400", "#008000", "#9147FF", "#1a1a1a", "#000000"}) {
        QTest::newRow(name) << QColor(name);
    }
}

void TestColorUtils::testDarkColorsBecomeReadable() {
    QFETCH(QColor, color);

    QColor result = usernameColor(color);

    for (const QColor& row : {CHAT_BACKGROUND, tintedRow(HIGHLIGHT_TINT),
                              tintedRow(SUBSCRIPTION_TINT), tintedRow(RAID_TINT)}) {
        QVERIFY2(contrastRatio(result, row) >= MIN_TEXT_CONTRAST,
                 qPrintable(result.name() + " on " + row.name()));
    }
    QVERIFY2(contrastRatio(result, LIGHTEST_ROW_BACKGROUND) < MIN_TEXT_CONTRAST + 0.2,
             "lightened more than needed");

    // Hue is kept, within 8-bit rounding; grays have no hue (-1)
    if (color.hslHue() < 0) {
        QCOMPARE(result.hslHue(), -1);
    } else {
        int diff = qAbs(result.hslHue() - color.hslHue());
        QVERIFY2(qMin(diff, 360 - diff) <= 2, qPrintable(result.name()));
    }
}

void TestColorUtils::testReadableColorIsUnchanged() {
    for (const char* name : {"#1E90FF", "#FF7F50", "#00FF7F", "#FFFFFF"}) {
        QCOMPARE(usernameColor(QColor(name)), QColor(name));
    }
}

void TestColorUtils::testInvalidUsernameColorFallsBackToPurple() {
    QCOMPARE(usernameColor(QColor()), usernameColor(QColor("#9147ff")));
}

void TestColorUtils::testDefaultTwitchColorIsStable() {
    // Pinned value: the color must not change between runs, platforms or Qt versions
    QCOMPARE(defaultTwitchColor("SomeUser"), QColor("#FF0000"));
    QCOMPARE(defaultTwitchColor("someuser"), defaultTwitchColor("SomeUser"));
}

void TestColorUtils::testDefaultTwitchColorVariesByName() {
    QSet<QRgb> colors;
    for (int i = 0; i < 100; ++i) {
        colors.insert(defaultTwitchColor(QString("user%1").arg(i)).rgb());
    }
    QVERIFY(colors.size() > 10);
}

QTEST_MAIN(TestColorUtils)
#include "test_color_utils.moc"
