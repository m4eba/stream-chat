#include <QtTest/QtTest>

/**
 * GUI tests for flow tab bar
 */
class TestFlowTabBar : public QObject {
    Q_OBJECT

private slots:
    void testTabCreation();
    void testTabReordering();
    void testTabClosing();

};

void TestFlowTabBar::testTabCreation() {
    // Placeholder test
    QVERIFY(true);
}

void TestFlowTabBar::testTabReordering() {
    // Placeholder test
    QVERIFY(true);
}

void TestFlowTabBar::testTabClosing() {
    // Placeholder test
    QVERIFY(true);
}

QTEST_MAIN(TestFlowTabBar)
#include "test_flow_tab_bar.moc"
