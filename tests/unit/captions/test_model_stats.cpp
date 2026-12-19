#include <QtTest>
#include "local_models/model_stats.h"

class TestModelStats : public QObject {
    Q_OBJECT
    static QJsonObject counters(int busy, int done) { return {{"busy", busy}, {"done", done}, {"waiting", 2}}; }
private slots:
    void percentilesIgnoreWhatIsOld() {
        ModelStats::Series series;
        QVERIFY(!series.percentile(0.5, 0));
        series.add(100, 0);
        for (int i = 1; i <= 10; ++i) series.add(i, ModelStats::KEPT + i);
        QCOMPARE(series.percentile(0.5, ModelStats::KEPT + 10), 5.0);
        QCOMPARE(series.percentile(0.9, ModelStats::KEPT + 10), 9.0);
        QCOMPARE(series.samples(ModelStats::KEPT + 10).size(), 10);
        QVERIFY(series.samples(3 * ModelStats::KEPT).isEmpty());  // Also without a new one
    }
    void loadAndSpeedFollowFromTheCounters() {
        ModelStats stats;
        stats.addStats(counters(0, 0), 1000);
        QVERIFY(!stats.averageLoad(30000) && !stats.speed());
        stats.addStats(counters(500, 5000), 2000);
        stats.addStats(counters(500, 5000), 3000);
        QCOMPARE(stats.load().size(), 2);
        QCOMPARE(stats.averageLoad(30000), 0.25);
        QCOMPARE(stats.averageLoad(1000), 0.0);
        QCOMPARE(stats.speed(), 10000.0);  // For each second of work
        QCOMPARE(stats.waiting(), 2);
        stats.addStats(counters(2000, 5000), 6000);
        QCOMPARE(stats.load().last().value, 0.375);  // Since 2000, not only the last second
        stats.addStats(counters(6100, 5000), 10000);
        QCOMPARE(stats.load().last().value, 1.0);
    }
    void theProcessIsMeasured() {
        ModelStats stats;
        stats.addStats({{"cpu", 100}, {"memory", 30}, {"fileMemory", 20}, {"gpuMemory", 10}}, 1000);
        QVERIFY(!stats.cpuLoad(30000));
        stats.addStats({{"cpu", 2100}, {"memory", 40}}, 2000);
        stats.addStats({{"cpu", 2100}, {"memory", 40}}, 3000);
        QCOMPARE(stats.cpuLoad(30000), 1.0);  // Can be more than one core
        QCOMPARE(stats.cpuLoad(1000), 0.0);
        QCOMPARE(stats.memory().ram, 40);
        QCOMPARE(stats.memory().gpu, 0);
    }
    void aNewStartForgetsEverything() {
        ModelStats stats;
        stats.addStats(counters(500, 5), 1000);
        stats.results = 3;
        stats.start({{"device", "fake"}, {"gpuShare", 0.5}});
        QCOMPARE(stats.device(), "fake");
        QCOMPARE(stats.gpuShare(), 0.5);
        QCOMPARE(stats.results, 0);
        QVERIFY(!stats.speed());
    }
};

QTEST_GUILESS_MAIN(TestModelStats)
#include "test_model_stats.moc"
