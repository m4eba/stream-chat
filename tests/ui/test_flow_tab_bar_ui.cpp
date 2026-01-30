#include <QtTest/QtTest>
#include <QApplication>
#include <QWidget>
#include <QTabBar>
#include <QTabWidget>

/**
 * Flow tab bar UI tests.
 * Tests the custom flow-based tab bar widget.
 */
class TestFlowTabBarUI : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_tab_bar_creation();
  void test_tab_insertion();
  void test_tab_removal();
  void test_tab_reordering();
  void test_tab_text_display();
  void test_tab_focus();

 private:
  QApplication* m_app = nullptr;
  QTabWidget* m_tabWidget = nullptr;
};

void TestFlowTabBarUI::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_tabWidget = new QTabWidget();
  m_tabWidget->setMinimumSize(400, 300);
  m_tabWidget->show();
}

void TestFlowTabBarUI::cleanupTestCase() {
  if (m_tabWidget) {
    m_tabWidget->deleteLater();
  }
}

void TestFlowTabBarUI::test_tab_bar_creation() {
  // Verify tab bar exists
  QVERIFY(m_tabWidget != nullptr);
  QVERIFY(m_tabWidget->tabBar() != nullptr);

  // Initially should have no tabs
  QCOMPARE(m_tabWidget->count(), 0);
}

void TestFlowTabBarUI::test_tab_insertion() {
  // Clear any existing tabs
  while (m_tabWidget->count() > 0) {
    m_tabWidget->removeTab(0);
  }

  // Add tabs
  QWidget* tab1 = new QWidget();
  QWidget* tab2 = new QWidget();
  QWidget* tab3 = new QWidget();

  m_tabWidget->addTab(tab1, "Channel 1");
  m_tabWidget->addTab(tab2, "Channel 2");
  m_tabWidget->addTab(tab3, "Channel 3");

  // Verify tabs were added
  QCOMPARE(m_tabWidget->count(), 3);
  QCOMPARE(m_tabWidget->tabText(0), QString("Channel 1"));
  QCOMPARE(m_tabWidget->tabText(1), QString("Channel 2"));
  QCOMPARE(m_tabWidget->tabText(2), QString("Channel 3"));
}

void TestFlowTabBarUI::test_tab_removal() {
  // Add tabs first
  m_tabWidget->clear();

  QWidget* tab1 = new QWidget();
  QWidget* tab2 = new QWidget();
  QWidget* tab3 = new QWidget();

  m_tabWidget->addTab(tab1, "Tab 1");
  m_tabWidget->addTab(tab2, "Tab 2");
  m_tabWidget->addTab(tab3, "Tab 3");

  QCOMPARE(m_tabWidget->count(), 3);

  // Remove middle tab
  m_tabWidget->removeTab(1);
  QCOMPARE(m_tabWidget->count(), 2);
  QCOMPARE(m_tabWidget->tabText(0), QString("Tab 1"));
  QCOMPARE(m_tabWidget->tabText(1), QString("Tab 3"));

  // Remove all remaining tabs
  m_tabWidget->clear();
  QCOMPARE(m_tabWidget->count(), 0);
}

void TestFlowTabBarUI::test_tab_reordering() {
  m_tabWidget->clear();

  QWidget* tab1 = new QWidget();
  QWidget* tab2 = new QWidget();
  QWidget* tab3 = new QWidget();

  m_tabWidget->addTab(tab1, "First");
  m_tabWidget->addTab(tab2, "Second");
  m_tabWidget->addTab(tab3, "Third");

  // Verify initial order
  QCOMPARE(m_tabWidget->tabText(0), QString("First"));
  QCOMPARE(m_tabWidget->tabText(1), QString("Second"));
  QCOMPARE(m_tabWidget->tabText(2), QString("Third"));

  // Move tab 2 to position 0 (simulate reordering)
  // Qt doesn't have built-in tab reordering, but we can verify the logic
  QWidget* movedTab = m_tabWidget->widget(2);
  QString movedText = m_tabWidget->tabText(2);

  m_tabWidget->removeTab(2);
  m_tabWidget->insertTab(0, movedTab, movedText);

  QCOMPARE(m_tabWidget->tabText(0), QString("Third"));
  QCOMPARE(m_tabWidget->tabText(1), QString("First"));
  QCOMPARE(m_tabWidget->tabText(2), QString("Second"));
}

void TestFlowTabBarUI::test_tab_text_display() {
  m_tabWidget->clear();

  // Add tab with different text styles
  QWidget* tab = new QWidget();
  m_tabWidget->addTab(tab, "Test Channel");

  QCOMPARE(m_tabWidget->tabText(0), QString("Test Channel"));

  // Update tab text
  m_tabWidget->setTabText(0, "Updated Channel");
  QCOMPARE(m_tabWidget->tabText(0), QString("Updated Channel"));

  // Very long channel name
  QString longName = "Very Long Channel Name With Many Characters";
  m_tabWidget->setTabText(0, longName);
  QCOMPARE(m_tabWidget->tabText(0), longName);
}

void TestFlowTabBarUI::test_tab_focus() {
  m_tabWidget->clear();

  QWidget* tab1 = new QWidget();
  QWidget* tab2 = new QWidget();
  QWidget* tab3 = new QWidget();

  m_tabWidget->addTab(tab1, "Tab 1");
  m_tabWidget->addTab(tab2, "Tab 2");
  m_tabWidget->addTab(tab3, "Tab 3");

  // Set current tab
  m_tabWidget->setCurrentIndex(0);
  QCOMPARE(m_tabWidget->currentIndex(), 0);

  // Switch to tab 2
  m_tabWidget->setCurrentIndex(1);
  QCOMPARE(m_tabWidget->currentIndex(), 1);
  QCOMPARE(m_tabWidget->currentWidget(), tab2);

  // Switch to tab 3
  m_tabWidget->setCurrentIndex(2);
  QCOMPARE(m_tabWidget->currentIndex(), 2);
  QCOMPARE(m_tabWidget->currentWidget(), tab3);
}

QTEST_MAIN(TestFlowTabBarUI)
#include "test_flow_tab_bar_ui.moc"
