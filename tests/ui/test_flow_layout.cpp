#include <QtTest/QtTest>
#include "ui/flow_layout.h"

class TestFlowLayout : public QObject {
    Q_OBJECT
private slots:
    void exactFitDoesNotWrap() {
        FlowLayout layout(nullptr, 2, 0, 3);
        layout.addItem(new QSpacerItem(30, 10, QSizePolicy::Fixed, QSizePolicy::Fixed));
        layout.addItem(new QSpacerItem(30, 10, QSizePolicy::Fixed, QSizePolicy::Fixed));
        QCOMPARE(layout.heightForWidth(64), 14);
        QCOMPARE(layout.heightForWidth(63), 27);
        layout.setGeometry(QRect(0, 0, 64, 100));
        QCOMPARE(layout.itemAt(0)->geometry(), QRect(2, 2, 30, 10));
        QCOMPARE(layout.itemAt(1)->geometry(), QRect(32, 2, 30, 10));
    }
    void centersDifferentHeights() {
        FlowLayout layout(nullptr, 0, 0, 0);
        layout.addItem(new QSpacerItem(30, 20, QSizePolicy::Fixed, QSizePolicy::Fixed));
        layout.addItem(new QSpacerItem(30, 10, QSizePolicy::Fixed, QSizePolicy::Fixed));
        layout.setGeometry(QRect(0, 0, 60, 100));
        QCOMPARE(layout.itemAt(1)->geometry().y(), 5);
        QCOMPARE(layout.heightForWidth(60), 20);
    }
    void supportsItemsWithoutWidgetsAndDefaultSpacing() {
        FlowLayout layout;
        layout.addItem(new QSpacerItem(20, 10));
        layout.setGeometry(QRect(0, 0, 100, 100));
        QCOMPARE(layout.count(), 1);
        QVERIFY(!layout.takeAt(-1));
        QVERIFY(!layout.takeAt(1));
        delete layout.takeAt(0);
        QCOMPARE(layout.count(), 0);
    }
};
QTEST_MAIN(TestFlowLayout)
#include "test_flow_layout.moc"
