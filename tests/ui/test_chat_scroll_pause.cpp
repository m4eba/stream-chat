#include <QtTest/QtTest>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QWheelEvent>
#include "core/models/chat_message.h"
#include "ui/chat/chat_paint_view.h"

/**
 * Scrolling up in the chat pauses auto-scroll: the visible messages must not
 * move until the user scrolls back to the bottom.
 */
class TestChatScrollPause : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void follows_new_messages_by_default();
    void small_scroll_up_pauses();
    void scrollbar_up_pauses();
    void paused_view_is_stable_at_message_limit();
    void paused_view_keeps_oldest_messages();
    void paused_view_survives_refresh();
    void resize_keeps_paused();
    void scroll_back_down_resumes();
    void end_key_resumes_and_trims();
    void clear_resumes();
    void resume_button_counts_and_resumes();
    void resume_button_fits_narrow_pane();

private:
    ChatMessage makeMessage();
    void addMessages(int count);
    void wheel(int angleDelta);
    QImage text();
    QScrollBar* bar() const { return m_view->findChild<QScrollBar*>(); }
    QPushButton* button() const { return m_view->findChild<QPushButton*>(); }
    bool following() const { return bar()->value() == bar()->maximum(); }

    QTemporaryDir m_settingsDir;
    ChatPaintView* m_view = nullptr;
    QList<ChatMessage> m_sent;
};

void TestChatScrollPause::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settingsDir.path());
}

void TestChatScrollPause::init()
{
    m_sent.clear();
    m_view = new ChatPaintView();
    m_view->setMessageLimit(100);
    m_view->resize(400, 300);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
    addMessages(100);
}

void TestChatScrollPause::cleanup()
{
    delete m_view;
    m_view = nullptr;
}

ChatMessage TestChatScrollPause::makeMessage()
{
    const int n = m_sent.size();
    // Varying lengths, so messages wrap to different heights
    const QString content = QString("message %1 ").arg(n) + QString("word ").repeated(n % 7 * 8);
    const ChatUser user("1", "user", "User", PlatformType::Twitch);
    ChatMessage message(QString("id-%1").arg(n), "channel", user, content,
                        PlatformType::Twitch);
    m_sent.append(message);
    return message;
}

void TestChatScrollPause::addMessages(int count)
{
    for (int i = 0; i < count; i++) {
        m_view->addMessage(makeMessage());
    }
    QTest::qWait(120);  // Messages are added in 50ms batches
}

void TestChatScrollPause::wheel(int angleDelta)
{
    const QPointF pos(50, 50);
    QWheelEvent event(pos, m_view->mapToGlobal(pos), QPoint(), QPoint(0, angleDelta),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(m_view, &event);
}

// Rendered messages without the scroll bar and resume button. Painting may correct estimated
// heights, so render until that has settled.
QImage TestChatScrollPause::text()
{
    for (int i = 0; i < 3; i++) {
        m_view->grab();
    }
    QImage image(m_view->size(), QImage::Format_RGB32);
    m_view->render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground);
    return image;
}

void TestChatScrollPause::follows_new_messages_by_default()
{
    QVERIFY(bar()->maximum() > 0);
    const QImage before = text();
    addMessages(5);
    QVERIFY(following());
    QVERIFY(text() != before);
}

void TestChatScrollPause::small_scroll_up_pauses()
{
    wheel(20);  // 10px, like a single touchpad step
    const QImage before = text();
    addMessages(5);
    QVERIFY(!following());
    QCOMPARE(text(), before);
}

void TestChatScrollPause::scrollbar_up_pauses()
{
    bar()->setValue(bar()->value() - 20);
    const QImage before = text();
    addMessages(5);
    QVERIFY(!following());
    QCOMPARE(text(), before);
}

void TestChatScrollPause::paused_view_is_stable_at_message_limit()
{
    wheel(600);
    const QImage before = text();
    for (int i = 0; i < 5; i++) {
        addMessages(50);  // More than the limit in total
        QCOMPARE(text(), before);
    }
}

void TestChatScrollPause::paused_view_keeps_oldest_messages()
{
    QTest::keyClick(m_view, Qt::Key_Home);
    const QImage before = text();
    addMessages(150);
    QCOMPARE(text(), before);
}

void TestChatScrollPause::paused_view_survives_refresh()
{
    wheel(600);
    const QImage before = text();
    m_view->refreshMessages(m_sent);
    QCOMPARE(text(), before);
}

void TestChatScrollPause::resize_keeps_paused()
{
    wheel(2000);
    const QImage before = text();
    m_view->resize(250, 300);
    text();
    m_view->resize(400, 300);
    text();
    QVERIFY(!following());
    const QImage after = text();
    addMessages(5);
    QCOMPARE(text(), after);
    QCOMPARE(after.size(), before.size());
}

void TestChatScrollPause::scroll_back_down_resumes()
{
    wheel(600);
    wheel(-600);
    addMessages(5);
    QVERIFY(following());
}

void TestChatScrollPause::end_key_resumes_and_trims()
{
    const int maximumAtLimit = bar()->maximum();
    QTest::keyClick(m_view, Qt::Key_Home);
    addMessages(140);
    QVERIFY(bar()->maximum() > maximumAtLimit * 2);

    QTest::keyClick(m_view, Qt::Key_End);
    addMessages(40);
    QVERIFY(following());
    QVERIFY(bar()->maximum() < maximumAtLimit * 3 / 2);
}

void TestChatScrollPause::clear_resumes()
{
    wheel(600);
    m_view->clearMessages();
    addMessages(100);
    QVERIFY(bar()->maximum() > 0);
    QVERIFY(following());
    QVERIFY(!button()->isVisible());
}

void TestChatScrollPause::resume_button_counts_and_resumes()
{
    QVERIFY(!button()->isVisible());

    wheel(600);
    QVERIFY(button()->isVisible());
    QCOMPARE(button()->text(), QString("Chat paused"));
    addMessages(1);
    QCOMPARE(button()->text(), QString("Chat paused – 1 new message"));
    addMessages(4);
    QCOMPARE(button()->text(), QString("Chat paused – 5 new messages"));

    QTest::mouseClick(button(), Qt::LeftButton);
    QVERIFY(following());
    QVERIFY(!button()->isVisible());
    addMessages(5);
    QVERIFY(following());

    wheel(600);
    QCOMPARE(button()->text(), QString("Chat paused"));
}

void TestChatScrollPause::resume_button_fits_narrow_pane()
{
    wheel(600);
    addMessages(5);
    m_view->resize(130, 300);
    QCOMPARE(button()->text(), QString("5 new"));
    QVERIFY(m_view->rect().contains(button()->geometry()));
}

QTEST_MAIN(TestChatScrollPause)
#include "test_chat_scroll_pause.moc"
