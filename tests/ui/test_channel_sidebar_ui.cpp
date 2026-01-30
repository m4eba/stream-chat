#include <QtTest/QtTest>
#include <QApplication>
#include <QListWidget>
#include <QListWidgetItem>

/**
 * Channel sidebar UI tests.
 * Tests the channel list sidebar widget.
 */
class TestChannelSidebarUI : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_sidebar_creation();
  void test_channel_item_addition();
  void test_channel_item_removal();
  void test_channel_selection();
  void test_channel_display_names();
  void test_live_status_display();
  void test_channel_ordering();

 private:
  QApplication* m_app = nullptr;
  QListWidget* m_sidebarWidget = nullptr;
};

void TestChannelSidebarUI::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_sidebarWidget = new QListWidget();
  m_sidebarWidget->setMinimumWidth(150);
  m_sidebarWidget->setMinimumHeight(300);
  m_sidebarWidget->show();
}

void TestChannelSidebarUI::cleanupTestCase() {
  if (m_sidebarWidget) {
    m_sidebarWidget->deleteLater();
  }
}

void TestChannelSidebarUI::test_sidebar_creation() {
  QVERIFY(m_sidebarWidget != nullptr);
  QVERIFY(m_sidebarWidget->isVisible());
  QCOMPARE(m_sidebarWidget->count(), 0);
}

void TestChannelSidebarUI::test_channel_item_addition() {
  m_sidebarWidget->clear();

  // Add channels
  QListWidgetItem* item1 = new QListWidgetItem("xqc");
  QListWidgetItem* item2 = new QListWidgetItem("shroud");
  QListWidgetItem* item3 = new QListWidgetItem("ludwig");

  m_sidebarWidget->addItem(item1);
  m_sidebarWidget->addItem(item2);
  m_sidebarWidget->addItem(item3);

  QCOMPARE(m_sidebarWidget->count(), 3);
  QCOMPARE(m_sidebarWidget->item(0)->text(), QString("xqc"));
  QCOMPARE(m_sidebarWidget->item(1)->text(), QString("shroud"));
  QCOMPARE(m_sidebarWidget->item(2)->text(), QString("ludwig"));
}

void TestChannelSidebarUI::test_channel_item_removal() {
  m_sidebarWidget->clear();

  // Add channels
  m_sidebarWidget->addItem("Channel 1");
  m_sidebarWidget->addItem("Channel 2");
  m_sidebarWidget->addItem("Channel 3");

  QCOMPARE(m_sidebarWidget->count(), 3);

  // Remove middle item
  delete m_sidebarWidget->takeItem(1);
  QCOMPARE(m_sidebarWidget->count(), 2);
  QCOMPARE(m_sidebarWidget->item(0)->text(), QString("Channel 1"));
  QCOMPARE(m_sidebarWidget->item(1)->text(), QString("Channel 3"));

  // Clear all
  m_sidebarWidget->clear();
  QCOMPARE(m_sidebarWidget->count(), 0);
}

void TestChannelSidebarUI::test_channel_selection() {
  m_sidebarWidget->clear();

  m_sidebarWidget->addItem("Channel A");
  m_sidebarWidget->addItem("Channel B");
  m_sidebarWidget->addItem("Channel C");

  // Select first channel
  m_sidebarWidget->setCurrentRow(0);
  QCOMPARE(m_sidebarWidget->currentRow(), 0);
  QCOMPARE(m_sidebarWidget->currentItem()->text(), QString("Channel A"));

  // Select second channel
  m_sidebarWidget->setCurrentRow(1);
  QCOMPARE(m_sidebarWidget->currentRow(), 1);
  QCOMPARE(m_sidebarWidget->currentItem()->text(), QString("Channel B"));

  // Select third channel
  m_sidebarWidget->setCurrentRow(2);
  QCOMPARE(m_sidebarWidget->currentRow(), 2);
  QCOMPARE(m_sidebarWidget->currentItem()->text(), QString("Channel C"));
}

void TestChannelSidebarUI::test_channel_display_names() {
  m_sidebarWidget->clear();

  // Test various channel name formats
  QStringList channelNames = {
      "simple",
      "with spaces",
      "WITH_UNDERSCORES",
      "with-dashes",
      "MixedCase",
      "123numbers",
  };

  for (const auto& name : channelNames) {
    m_sidebarWidget->addItem(name);
  }

  QCOMPARE(m_sidebarWidget->count(), channelNames.count());

  for (int i = 0; i < channelNames.count(); ++i) {
    QCOMPARE(m_sidebarWidget->item(i)->text(), channelNames[i]);
  }
}

void TestChannelSidebarUI::test_live_status_display() {
  m_sidebarWidget->clear();

  // Add items with different statuses
  QListWidgetItem* liveItem = new QListWidgetItem("● xqc (LIVE)");
  QListWidgetItem* offlineItem = new QListWidgetItem("○ shroud");

  m_sidebarWidget->addItem(liveItem);
  m_sidebarWidget->addItem(offlineItem);

  // Verify live status indicator
  QVERIFY(m_sidebarWidget->item(0)->text().contains("LIVE"));
  QVERIFY(!m_sidebarWidget->item(1)->text().contains("LIVE"));

  // In a real implementation, you might use:
  // - Different background colors
  // - Custom delegate rendering
  // - Icons or badges
  QCOMPARE(m_sidebarWidget->count(), 2);
}

void TestChannelSidebarUI::test_channel_ordering() {
  m_sidebarWidget->clear();

  // Add channels in specific order
  QStringList channels = {"zebra", "apple", "monkey", "banana"};
  for (const auto& channel : channels) {
    m_sidebarWidget->addItem(channel);
  }

  // Verify insertion order (not alphabetical by default)
  QCOMPARE(m_sidebarWidget->item(0)->text(), QString("zebra"));
  QCOMPARE(m_sidebarWidget->item(1)->text(), QString("apple"));
  QCOMPARE(m_sidebarWidget->item(2)->text(), QString("monkey"));
  QCOMPARE(m_sidebarWidget->item(3)->text(), QString("banana"));

  // Move item (simulate drag-drop reordering)
  QListWidgetItem* item = m_sidebarWidget->takeItem(1);  // Take "apple"
  m_sidebarWidget->insertItem(3, item);  // Insert at position 3

  // Verify new order
  QCOMPARE(m_sidebarWidget->item(0)->text(), QString("zebra"));
  QCOMPARE(m_sidebarWidget->item(1)->text(), QString("monkey"));
  QCOMPARE(m_sidebarWidget->item(2)->text(), QString("banana"));
  QCOMPARE(m_sidebarWidget->item(3)->text(), QString("apple"));
}

QTEST_MAIN(TestChannelSidebarUI)
#include "test_channel_sidebar_ui.moc"
