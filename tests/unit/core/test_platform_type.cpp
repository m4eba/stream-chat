#include <QtTest/QtTest>
#include "core/models/platform_type.h"

class TestPlatformType : public QObject {
    Q_OBJECT

private slots:
    void testTwitchPlatform();
    void testKickPlatform();
    void testPlatformComparison();
    void testPlatformEquality();
    void testPlatformInequality();

};

void TestPlatformType::testTwitchPlatform() {
    PlatformType platform = PlatformType::Twitch;

    QCOMPARE(platform, PlatformType::Twitch);
    QVERIFY(platform != PlatformType::Kick);
}

void TestPlatformType::testKickPlatform() {
    PlatformType platform = PlatformType::Kick;

    QCOMPARE(platform, PlatformType::Kick);
    QVERIFY(platform != PlatformType::Twitch);
}

void TestPlatformType::testPlatformComparison() {
    PlatformType twitch = PlatformType::Twitch;
    PlatformType kick = PlatformType::Kick;

    QVERIFY(twitch != kick);
    QVERIFY(twitch == twitch);
    QVERIFY(kick == kick);
}

void TestPlatformType::testPlatformEquality() {
    PlatformType p1 = PlatformType::Twitch;
    PlatformType p2 = PlatformType::Twitch;

    QCOMPARE(p1, p2);
    QVERIFY(p1 == p2);
}

void TestPlatformType::testPlatformInequality() {
    PlatformType p1 = PlatformType::Twitch;
    PlatformType p2 = PlatformType::Kick;

    QVERIFY(p1 != p2);
    QVERIFY(!(p1 == p2));
}

QTEST_MAIN(TestPlatformType)
#include "test_platform_type.moc"
