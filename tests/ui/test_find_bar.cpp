#include <QtTest>
#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QTextEdit>
#include "helpers/desktop_test_harness.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/find_bar.h"
#include "ui/chat/message_layout.h"
#include "ui/search/filter_window.h"
#include "ui/search/search_bar.h"
#include "ui/split/split_pane.h"

class TestFindBar : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    int tab = 0;

    ChatPaintView* chat() {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        for (auto* pane : app->window()->findChildren<SplitPane*>())
            if (pane->isVisible()) return pane->findChild<ChatPaintView*>();
        return nullptr;
    }
    static QLineEdit* edit(QWidget* list) { return list->findChild<QLineEdit*>("findEdit"); }
    static QString count(QWidget* list) { return list->findChild<QLabel*>("findCount")->text(); }
    static bool isVisible(ChatPaintView* list, const QString& text) {
        const auto found = list->findMessages(text);
        return found.size() == 1 && found.first().y >= 0 && found.first().y < list->height();
    }

private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void init() {
        tab = app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
    }
    void cleanup() {
        for (auto* window : app->window()->findChildren<FilterWindow*>()) window->close();
        app->clear();
    }

    void shortcutOpensItFromTheInputAndTheFloatingFilter() {
        app->clear();
        const int account = app->addAccount("viewer");
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        app->window()->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(app->window()));
        auto* list = chat();
        auto* input = list->parentWidget()->findChild<QTextEdit*>("chatMessageInput");
        QTRY_VERIFY(input && input->isEnabled());
        input->setFocus();
        QTest::keyClick(input, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(edit(list) && edit(list)->isVisible() && edit(list)->hasFocus());
        QTest::keyClick(edit(list), Qt::Key_Escape);
        QVERIFY(input->hasFocus());

        app->publish("alpha", "hello", {}, "Anna");
        QTRY_COMPARE(list->messageCount(), 1);
        FilterWindow::open(app->window(), MessageQuery("from:anna", MessageQuery::Kind::Filter),
                           app->window()->geometry().center());
        auto* filter = app->window()->findChild<FilterWindow*>();
        QApplication::setActiveWindow(filter);  // There is no window manager to do it
        auto* search = filter->findChild<SearchBar*>();
        search->setFocus();
        QTest::keyClick(search, Qt::Key_F, Qt::ControlModifier);
        auto* filtered = filter->findChild<ChatPaintView*>();
        QVERIFY(edit(filtered) && edit(filtered)->isVisible());
        QVERIFY(!edit(list)->isVisible());
        QTest::keyClicks(edit(filtered), "hell");
        QCOMPARE(count(filtered), QString("1 of 1"));
        QTest::keyClick(edit(filtered), Qt::Key_Escape);
        QVERIFY(!edit(filtered)->isVisible() && filter->isVisible());  // Only the bar closes
    }
    void stepsThroughTheMatches() {
        for (int i = 0; i < 100; ++i)
            app->publish("alpha", i % 25 == 3 ? QString("a Needle %1").arg(i) : QString("hay %1").arg(i), {}, i == 60 ? "Needlework" : "Bob");
        QTRY_COMPARE(chat()->messageCount(), 100);
        auto* list = chat();
        FindBar::open(app->window());
        QTest::keyClicks(edit(list), "needle");
        QCOMPARE(count(list), QString("5 of 5"));  // Starts with the newest, names count as well
        QVERIFY(isVisible(list, "needle 78"));
        QTest::keyClick(edit(list), Qt::Key_Return);
        QCOMPARE(count(list), QString("4 of 5"));
        QVERIFY(isVisible(list, "hay 60"));
        QTest::keyClick(edit(list), Qt::Key_Up);
        QTest::keyClick(edit(list), Qt::Key_Return);
        QTest::keyClick(edit(list), Qt::Key_Return);
        QCOMPARE(count(list), QString("1 of 5"));
        QVERIFY(isVisible(list, "needle 3"));
        QTest::keyClick(edit(list), Qt::Key_Return);
        QCOMPARE(count(list), QString("5 of 5"));  // Around the end
        QTest::keyClick(edit(list), Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(count(list), QString("1 of 5"));
        QTest::keyClicks(edit(list), "s");
        QCOMPARE(count(list), QString("No matches"));
        edit(list)->clear();
        QCOMPARE(count(list), QString());
    }
    void countsNewMessagesAndKeepsItsPlace() {
        app->publish("alpha", "needle one", {}, "Bob");
        app->publish("alpha", "needle two", {}, "Bob");
        QTRY_COMPARE(chat()->messageCount(), 2);
        auto* list = chat();
        FindBar::open(app->window());
        edit(list)->setText("needle");
        QTest::keyClick(edit(list), Qt::Key_Return);
        QCOMPARE(count(list), QString("1 of 2"));
        app->publish("alpha", "needle three", {}, "Bob");
        QTRY_COMPARE(count(list), QString("1 of 3"));
        list->clearMessages();
        QTRY_COMPARE(count(list), QString("No matches"));
    }
    void escapeClosesItAndReturnsTheFocus() {
        auto* list = chat();
        list->setFocus();
        FindBar::open(app->window());
        edit(list)->setText("needle");
        QCOMPARE(app->window()->focusWidget(), edit(list));
        QTest::keyClick(edit(list), Qt::Key_Escape);
        QVERIFY(!edit(list)->isVisible());
        FindBar::open(app->window());
        QCOMPARE(edit(list)->selectedText(), QString("needle"));  // Ready to be replaced
        QCOMPARE(list->findChildren<FindBar*>().size(), 1);
    }
    void findsInTheViewThatHasTheFocus() {
        app->publish("alpha", "hello", {}, "Anna");
        QTRY_COMPARE(chat()->messageCount(), 1);
        auto* manager = ChatTabManager::instance();
        manager->openView(MessageQuery("from:anna", MessageQuery::Kind::Filter).view());
        auto* list = chat();
        FindBar::open(app->window());
        edit(list)->setText("HELL");
        QCOMPARE(count(list), QString("1 of 1"));
    }
    void findsInTheFocusedPaneOfASplit() {
        auto* manager = ChatTabManager::instance();
        const int id = tab;
        manager->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, "bravo", 0}), "bravo",
                              manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        const auto visiblePanes = [&]() {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QList<ChatPaintView*> lists;
            for (auto* pane : app->window()->findChildren<SplitPane*>())
                if (pane->isVisible()) lists.append(pane->findChild<ChatPaintView*>());
            return lists;
        };
        QTRY_COMPARE(visiblePanes().size(), 2);
        const auto lists = visiblePanes();
        for (int i : {1, 0}) {
            lists[i]->setFocus();
            FindBar::open(app->window());
            QVERIFY(edit(lists[i]) && edit(lists[i])->isVisible());
            QCOMPARE(app->window()->focusWidget(), edit(lists[i]));
            QVERIFY(i == 0 || !edit(lists[0]));  // The other pane stays as it is
        }
    }
    void marksTheTextAcrossWords() {
        ChatMessage message("m", "c", ChatUser("1", "anna", "Anna", PlatformType::Twitch), "one two three", PlatformType::Twitch);
        message.setFragments({{FragmentType::Text, "one two three"}});
        MessageLayout layout(message);
        QVERIFY(layout.contains("ONE TWO") && layout.contains("nna") && !layout.contains("four"));
        layout.layout(600, 28, 10, true, true);
        const auto marks = layout.findText("e t");  // "one two" is made of one element per word
        QCOMPARE(marks.size(), 2);
        QVERIFY(marks[0].width() > 0 && marks[0].right() < marks[1].right());
        QCOMPARE(marks[0].top(), marks[1].top());
        QVERIFY(layout.findText("").isEmpty());
    }
};
QTEST_MAIN(TestFindBar)
#include "test_find_bar.moc"
