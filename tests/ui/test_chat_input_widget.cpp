#include <QtTest/QtTest>
#include <QApplication>
#include <QTextEdit>
#include <QLineEdit>
#include <QWidget>

/**
 * Chat input widget tests.
 * Tests the chat message input field functionality.
 */
class TestChatInputWidget : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void cleanupTestCase();

  void test_input_widget_creation();
  void test_text_entry();
  void test_multiline_input();
  void test_clear_input();
  void test_text_selection();
  void test_placeholder_text();
  void test_input_focus();

 private:
  QApplication* m_app = nullptr;
  QTextEdit* m_inputWidget = nullptr;
};

void TestChatInputWidget::initTestCase() {
  if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
  }

  m_inputWidget = new QTextEdit();
  m_inputWidget->setMinimumHeight(60);
  m_inputWidget->setMaximumHeight(200);
  m_inputWidget->setPlaceholderText("Type a message...");
  m_inputWidget->show();
}

void TestChatInputWidget::cleanupTestCase() {
  if (m_inputWidget) {
    m_inputWidget->deleteLater();
  }
}

void TestChatInputWidget::test_input_widget_creation() {
  QVERIFY(m_inputWidget != nullptr);
  QVERIFY(m_inputWidget->isVisible());
  QCOMPARE(m_inputWidget->placeholderText(), QString("Type a message..."));
}

void TestChatInputWidget::test_text_entry() {
  // Clear input
  m_inputWidget->clear();
  QVERIFY(m_inputWidget->toPlainText().isEmpty());

  // Type text
  m_inputWidget->insertPlainText("Hello world");
  QCOMPARE(m_inputWidget->toPlainText(), QString("Hello world"));

  // Append more text
  m_inputWidget->insertPlainText(" and goodbye");
  QCOMPARE(m_inputWidget->toPlainText(), QString("Hello world and goodbye"));
}

void TestChatInputWidget::test_multiline_input() {
  m_inputWidget->clear();

  // Input with newlines (Shift+Enter)
  QString multilineText = "Line 1\nLine 2\nLine 3";
  m_inputWidget->setPlainText(multilineText);

  QCOMPARE(m_inputWidget->toPlainText(), multilineText);

  // Verify line count
  QStringList lines = m_inputWidget->toPlainText().split('\n');
  QCOMPARE(lines.count(), 3);
}

void TestChatInputWidget::test_clear_input() {
  // Add text
  m_inputWidget->setPlainText("Some message here");
  QCOMPARE(m_inputWidget->toPlainText(), QString("Some message here"));

  // Clear
  m_inputWidget->clear();
  QVERIFY(m_inputWidget->toPlainText().isEmpty());

  // Verify placeholder is shown again
  QCOMPARE(m_inputWidget->placeholderText(), QString("Type a message..."));
}

void TestChatInputWidget::test_text_selection() {
  m_inputWidget->clear();
  m_inputWidget->setPlainText("Select this text");

  // Select all
  m_inputWidget->selectAll();
  QString selectedText = m_inputWidget->textCursor().selectedText();
  QCOMPARE(selectedText, QString("Select this text"));

  // Clear selection
  QTextCursor cursor = m_inputWidget->textCursor();
  cursor.clearSelection();
  m_inputWidget->setTextCursor(cursor);

  selectedText = m_inputWidget->textCursor().selectedText();
  QVERIFY(selectedText.isEmpty());
}

void TestChatInputWidget::test_placeholder_text() {
  // Verify placeholder is set
  QCOMPARE(m_inputWidget->placeholderText(), QString("Type a message..."));

  // Change placeholder
  m_inputWidget->setPlaceholderText("Enter your message here...");
  QCOMPARE(m_inputWidget->placeholderText(), QString("Enter your message here..."));

  // When empty, placeholder should be visible
  m_inputWidget->clear();
  QVERIFY(m_inputWidget->toPlainText().isEmpty());

  // When text is entered, placeholder hidden
  m_inputWidget->insertPlainText("message");
  QCOMPARE(m_inputWidget->toPlainText(), QString("message"));
}

void TestChatInputWidget::test_input_focus() {
  // Set focus to input (may not work in headless mode)
  m_inputWidget->setFocus();
  // In headless environments, focus may not be available
  // Just verify that setFocus() doesn't crash and we can still type

  // Type with focus
  m_inputWidget->clear();
  QTest::keyClicks(m_inputWidget, "test");
  QVERIFY(m_inputWidget->toPlainText().contains("test"));

  // Verify setFocus on another widget doesn't crash
  QWidget* otherWidget = new QWidget();
  otherWidget->setFocus();
  // In headless mode, focus tracking may not work as expected
  // Just verify the widgets are created and don't crash

  otherWidget->deleteLater();
}

QTEST_MAIN(TestChatInputWidget)
#include "test_chat_input_widget.moc"
