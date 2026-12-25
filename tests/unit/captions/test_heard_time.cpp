#include <QtTest>
#include "whisper/heard_time.h"

class TestHeardTime : public QObject {
    Q_OBJECT
private slots:
    void gapsOnlyMoveWhatWasHeardAfterThem() {
        HeardTime time;
        time.skip(0);
        time.hear(100);
        QCOMPARE(time.position(), 100);
        time.skip(1000);
        time.hear(50);
        time.skip(500);
        time.hear(10);
        QCOMPARE(time.positionOf(0), 0);
        QCOMPARE(time.positionOf(99), 99);
        QCOMPARE(time.positionOf(100), 1100);
        QCOMPARE(time.positionOf(149), 1149);
        QCOMPARE(time.positionOf(150), 1650);
        QCOMPARE(time.position(), 1660);
    }
};

QTEST_MAIN(TestHeardTime)
#include "test_heard_time.moc"
