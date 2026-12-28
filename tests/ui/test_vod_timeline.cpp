#include <QtTest>
#include <QApplication>
#include <QScreen>
#include <QTemporaryDir>
#include "ui/vod/vod_timeline.h"

class TestVodTimeline : public QObject {
    Q_OBJECT

private slots:
    void thePreviewFollowsToAnotherMonitor()
    {
        QCOMPARE(QGuiApplication::screens().size(), 2);
        QWidget player;
        player.resize(600, 300);
        auto* timeline = new VodTimeline(&player);
        timeline->setGeometry(0, 270, 600, 20);
        Vod vod;
        vod.duration = 100;
        timeline->setVod(vod);
        auto* preview = timeline->findChild<QWidget*>("vodTimelinePreview");

        // Also back again
        for (const QPoint& corner : {QPoint(200, 300), QPoint(1400, 300), QPoint(200, 300)}) {
            player.move(corner);
            player.show();
            for (const int x : {300, 310}) {
                QTest::mouseMove(timeline, {x, 10});
                QTRY_VERIFY(preview->isVisible());
                const QPoint mouse = timeline->mapToGlobal(QPoint(x, 0));
                QTRY_COMPARE(preview->x() + preview->width() / 2, mouse.x());
                QCOMPARE(preview->y() + preview->height(), mouse.y() - 6);
            }
        }

        // It stays inside the monitor of the player
        player.move(1000, 300);
        QTest::mouseMove(timeline, {20, 10});
        QTRY_COMPARE(preview->x(), 1000);
        QTest::mouseMove(timeline, {5, 10});
        QTRY_COMPARE(preview->x(), 1000);
    }
};

int main(int argc, char** argv)
{
    // Qt's offscreen platform can have several monitors, Xvfb only has one
    const QTemporaryDir dir;
    QFile config(dir.filePath("screens.json"));
    if (!config.open(QIODevice::WriteOnly)) return 1;
    config.write(R"({"screens": [
        {"name": "left", "x": 0, "y": 0, "width": 1000, "height": 800, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "right", "x": 1000, "y": 0, "width": 1000, "height": 800, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
    ]})");
    config.close();
    qputenv("QT_QPA_PLATFORM", "offscreen:configfile=" + config.fileName().toUtf8());
    QApplication app(argc, argv);
    TestVodTimeline test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_vod_timeline.moc"
