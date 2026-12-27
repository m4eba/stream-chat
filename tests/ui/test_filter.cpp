#include <QtTest>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QToolTip>
#include "emotes/emote_cache.h"
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/window_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat_widget.h"
#include "ui/chat_window.h"
#include "ui/search/filter_view.h"
#include "ui/search/filter_window.h"
#include "ui/search/history_view.h"
#include "ui/split/chat_pane.h"
#include "ui/split/split_pane.h"

class TestFilter : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    QTemporaryDir m_logs;

    static MessageQuery query(const QString& input) { return MessageQuery(input, MessageQuery::Kind::Filter); }
    static void finishDeletes() { QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); }
    QList<FilterWindow*> windows() {
        finishDeletes();
        return app->window()->findChildren<FilterWindow*>();
    }
    FilterView* tabView(QWidget* window = nullptr) {
        finishDeletes();
        for (auto* pane : (window ? window : app->window())->findChildren<SplitPane*>())
            if (pane->isVisible() && pane->findChild<FilterView*>()) return pane->findChild<FilterView*>();
        return nullptr;
    }
    static int count(QWidget* view) { return view->findChild<ChatPaintView*>()->messageCount(); }
    static QString text(QWidget* view, const char* name) { return view->findChild<QLabel*>(name)->text(); }
    static QLineEdit* bar(QWidget* view) { return view->findChild<QLineEdit*>("searchBar"); }
    static void click(QWidget* view, const char* name) { view->findChild<QPushButton*>(name)->click(); }
    static QStringList suggestions(QWidget* view) {
        auto* list = view->findChild<QListWidget*>("searchSuggestions");
        QStringList texts;
        for (int row = 0; list->isVisible() && row < list->count(); ++row) texts.append(list->item(row)->text());
        return texts;
    }
    ChatPaintView* chat() {
        finishDeletes();
        for (auto* pane : app->window()->findChildren<ChatPane*>())
            if (pane->isVisible()) return pane->findChild<ChatPaintView*>();
        return nullptr;
    }
    // Clicks the nth element of the first row that has the cursor of a link
    static bool clickUser(ChatPaintView* view, int index) {
        bool wasLink = false;
        for (int x = 0; x < view->width(); x += 4) {
            QMouseEvent move(QEvent::MouseMove, QPointF(x, 8), view->mapToGlobal(QPointF(x, 8)),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(view, &move);
            const bool isLink = view->cursor().shape() == Qt::PointingHandCursor;
            if (isLink && !wasLink && index-- == 0) {
                QTest::mouseClick(view, Qt::LeftButton, {}, {x, 8});
                return true;
            }
            wasLink = isLink;
        }
        return false;
    }
    // Moves the mouse over a row and returns the button that shows up there
    static QPushButton* contextButton(ChatPaintView* list, int y) {
        QMouseEvent move(QEvent::MouseMove, QPointF(60, y), list->mapToGlobal(QPointF(60, y)),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(list, &move);
        return list->findChild<QPushButton*>("contextButton");
    }
    FilterWindow* openWindow(const QString& input, const ConnectionKey& chat = {}) {
        FilterWindow::open(app->window(), query(input), app->window()->geometry().center(), chat);
        return windows().first();
    }
    int openTab(const QString& input) { return ChatTabManager::instance()->openView(query(input).view()); }

private slots:
    void initTestCase() {
        app = std::make_unique<DesktopTestHarness>();
        SettingsManager::instance()->setChatLogPath(m_logs.path());
        SettingsManager::instance()->setRawLogPath(m_logs.path() + "/raw");
    }
    void init() {
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
    }
    void cleanup() {
        for (auto* window : windows()) window->close();
        app->clear();
        SettingsManager::instance()->setMessageHistoryLimit(500);
    }

    void clickedNamesOpenTheFloatingFilter() {
        app->publish("alpha", "hello @Bob, how are you", "m1", "Anna");
        QTRY_COMPARE(chat()->messageCount(), 1);
        // A single message is shown at the top
        QTest::qWait(50);
        QVERIFY(clickUser(chat(), 0));
        QCOMPARE(windows().size(), 1);
        QCOMPARE(bar(windows().first())->text(), QString("from:anna in:alpha"));
        QCOMPARE(count(windows().first()), 1);

        QVERIFY(clickUser(chat(), 1));
        QCOMPARE(windows().size(), 1);  // Reused
        QCOMPARE(bar(windows().first())->text(), QString("from:Bob in:alpha"));
        QVERIFY(text(windows().first(), "queryEmpty").startsWith("No messages since"));
        emit windows().first()->findChild<ChatPaintView*>()->usernameClicked("Cleo", {});
        QCOMPARE(bar(windows().first())->text(), QString("from:Cleo in:alpha"));
    }
    void followsTheChatsItCovers() {
        app->open("bravo");
        QTRY_VERIFY(app->connected("bravo"));
        app->publish("alpha", "first in alpha", "a1", "Anna");
        app->publish("bravo", "first in bravo", "b1", "Anna");
        auto* connections = ChatConnectionManager::instance();
        QTRY_COMPARE(connections->messages({PlatformType::Twitch, "alpha", 0}).size(), 1);
        QTRY_COMPARE(connections->messages({PlatformType::Twitch, "bravo", 0}).size(), 1);
        openTab("");
        QCOMPARE(count(tabView()), 2);
        auto* window = openWindow("from:anna in:alpha");
        QCOMPARE(count(window), 1);
        QVERIFY(text(window, "queryStatus").startsWith("1 message since"));

        app->publish("alpha", "second", "a2", "Anna");
        app->publish("alpha", "someone else", "a3", "Bob");
        app->publish("bravo", "other chat", "b2", "Anna");
        QTRY_COMPARE(count(tabView()), 5);
        QCOMPARE(count(window), 2);
        bar(window)->setText("FIRST in:alpha in:bravo");
        QTest::keyClick(bar(window), Qt::Key_Return);
        QCOMPARE(count(window), 2);
        bar(window)->setText("in:charlie");
        QTest::keyClick(bar(window), Qt::Key_Return);
        QVERIFY(text(window, "queryEmpty").contains("not open"));
    }
    void offersChattersAndOpenChannels() {
        app->open("bravo");
        QTRY_VERIFY(app->connected("bravo"));
        for (const QString user : {"Joanna", "Anna", "Bob", "Annabel"}) app->publish("alpha", "hi", {}, user);
        auto* connections = ChatConnectionManager::instance();
        QTRY_COMPARE(connections->messages({PlatformType::Twitch, "alpha", 0}).size(), 4);
        auto* window = openWindow("");
        auto* edit = bar(window);
        QTest::mouseClick(edit, Qt::LeftButton);
        QCOMPARE(suggestions(window), QStringList({"from:", "mentions:", "in:"}));  // There are no old messages to date
        QTest::keyClicks(edit, "from:an");
        QCOMPARE(suggestions(window), QStringList({"from:Anna", "from:Annabel", "from:Joanna", "from:an", "from:*an*"}));
        QTest::keyClicks(edit, "na");
        QCOMPARE(suggestions(window), QStringList({"from:Anna", "from:Annabel", "from:Joanna", "from:*anna*"}));
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("from:Anna "));
        QCOMPARE(count(window), 1);
        QTest::keyClicks(edit, "in:AV");
        QCOMPARE(suggestions(window), QStringList({"in:bravo"}));
        QTest::keyClick(edit, Qt::Key_Escape);
        QVERIFY(window->isVisible());
        QTest::keyClick(edit, Qt::Key_Escape);
        QVERIFY(windows().isEmpty());
    }
    void matchesOutliveTheChat() {
        SettingsManager::instance()->setMessageHistoryLimit(10);
        const int other = openTab("from:anna");
        QCOMPARE(tabView()->query().input, QString("from:anna"));
        app->publish("alpha", "rare", "rare", "Anna");
        QTRY_COMPARE(count(tabView()), 1);
        ChatTabManager::instance()->setActiveTab(ChatTabManager::instance()->tabIdAtPosition(0));
        app->publish("alpha", "while the tab is hidden", {}, "Anna");
        for (int i = 0; i < 30; ++i) app->publish("alpha", QString("filler %1").arg(i), {}, "Bob");
        auto* connections = ChatConnectionManager::instance();
        const ConnectionKey key{PlatformType::Twitch, "alpha", 0};
        QTRY_VERIFY(!connections->messages(key).isEmpty() && connections->messages(key).last().rawContent() == "filler 29");
        QCOMPARE(connections->messages(key).size(), 10);
        ChatTabManager::instance()->setActiveTab(other);
        QCOMPARE(count(tabView()), 2);
        for (int i = 0; i < 30; ++i) app->publish("alpha", QString("more %1").arg(i), {}, "Anna");
        QTRY_COMPARE(LiveFilters::instance()->get("from:anna")->matches().last().message.rawContent(), QString("more 29"));
        const auto kept = LiveFilters::instance()->get("from:anna")->matches();
        QCOMPARE(kept.size(), 10);
        QCOMPARE(LiveFilters::instance()->get("from:anna")->since(), kept.first().message.timestamp());
    }
    void deletedMessagesAndClearedChats() {
        app->open("bravo");
        QTRY_VERIFY(app->connected("bravo"));
        openTab("");
        app->publish("alpha", "in alpha", "a1", "Anna");
        app->publish("bravo", "in bravo", "b1", "Anna");
        QTRY_COMPARE(count(tabView()), 2);
        const auto matches = [] { return LiveFilters::instance()->get("")->matches(); };
        const ConnectionKey alpha{PlatformType::Twitch, "alpha", 0};
        auto* manager = ChatTabManager::instance();
        emit manager->eventReceived(alpha, ChatEventPtr(new MessageDeletedEvent("alpha", PlatformType::Twitch, "b1")));
        const auto marked = matches();
        for (const auto& match : marked) QCOMPARE(match.message.isDeleted(), match.message.id() == "b1");
        emit manager->eventReceived(alpha, ChatEventPtr(new ChatEvent(ChatEventType::ChatCleared, "alpha", PlatformType::Twitch)));
        QCOMPARE(count(tabView()), 1);
        QCOMPARE(matches().first().message.id(), QString("b1"));
    }
    void sameChannelWithTwoAccounts() {
        app->clear();
        const int me = app->addAccount("me"), second = app->addAccount("second");
        app->open("alpha", me);
        app->open("alpha", second);
        QTRY_VERIFY(app->connected("alpha", me) && app->connected("alpha", second));
        openTab("");
        app->publish("alpha", "from others", "m1", "Anna");
        QTRY_COMPARE(count(tabView()), 1);
        QTest::qWait(100);
        QCOMPARE(count(tabView()), 1);
        // The other account receives what this one sent
        const ConnectionKey key{PlatformType::Twitch, "alpha", me};
        ChatTabManager::instance()->sendMessage(key, "my message");
        QTRY_COMPARE(count(tabView()), 2);
        auto received = ChatConnectionManager::instance()->messages(key).last();
        ChatMessage fromTwitch("real-id", "alpha", ChatUser("4711", "me", "me", PlatformType::Twitch), "my message", PlatformType::Twitch);
        fromTwitch.setTimestamp(QDateTime::currentDateTime());
        emit ChatTabManager::instance()->messageReceived({PlatformType::Twitch, "alpha", second}, fromTwitch);
        QTest::qWait(100);
        QCOMPARE(count(tabView()), 2);
    }
    void becomesATab() {
        app->publish("alpha", "hello", "m1", "Anna");
        QTRY_COMPARE(chat()->messageCount(), 1);
        click(openWindow("from:Anna in:alpha"), "filterOpenTab");
        QVERIFY(windows().isEmpty());
        auto* tabs = app->tabs()->tabBar();
        const int id = tabs->currentTabId();
        QCOMPARE(tabs->tabName(id), query("from:Anna in:alpha").shortTitle());
        auto* handle = DesktopTestHarness::tabHandle(tabs, id);
        QTRY_VERIFY(handle->findChild<QLabel*>("tabViewIcon")->isVisible());
        QVERIFY(handle->toolTip().startsWith("Filter: "));
        QCOMPARE(count(tabView()), 1);
        // Neither a channel nor a connection
        QCOMPARE(ChannelStore::instance()->channels().size(), 1);
        QCOMPARE(ChatConnectionManager::instance()->allConnectionKeys().size(), 1);

        bar(tabView())->setText("hello");
        QTRY_COMPARE(tabs->tabName(id), QString("hello"));
        QCOMPARE(ChatTabManager::instance()->tab(id)->mainView(), query("hello").view());
        // A name in a tab opens the floating filter and leaves the tab alone
        emit tabView()->findChild<ChatPaintView*>()->usernameClicked("Anna", {});
        QCOMPARE(bar(windows().first())->text(), QString("from:Anna"));
        QCOMPARE(tabView()->query().input, QString("hello"));
    }
    void becomesAWindow() {
        app->publish("alpha", "hello", "m1", "Anna");
        QTRY_COMPARE(chat()->messageCount(), 1);
        const auto before = WindowManager::instance()->windows().size();
        click(openWindow("from:Anna"), "filterOpenWindow");
        QVERIFY(windows().isEmpty());
        QCOMPARE(WindowManager::instance()->windows().size(), before + 1);
        auto* window = WindowManager::instance()->windows().last();
        QTRY_VERIFY(tabView(window));
        QCOMPARE(count(tabView(window)), 1);
        app->publish("alpha", "again", "m2", "Anna");
        QTRY_COMPARE(count(tabView(window)), 2);
        window->close();
    }
    void aWindowGetsOnlyTheFilter() {
        // The same filter is next to a chat in the main window
        auto* manager = ChatTabManager::instance();
        const int chatTab = manager->tabIdAtPosition(0);
        manager->addPaneToTab(chatTab, query("from:Anna").view(), {},
                              manager->tab(chatTab)->splitTree.rootId(), SplitDirection::Horizontal, false);
        click(openWindow("from:Anna"), "filterOpenWindow");
        auto* window = WindowManager::instance()->windows().last();
        QTRY_VERIFY(tabView(window));
        QCOMPARE(window->tabChatWidget()->splitContainer()->splitTree().allLeaves().size(), 1);
        window->close();
    }
    void editedFiltersLoadNoEmotes() {
        openTab("from:anna");
        app->httpRequests.clear();
        bar(tabView())->setText("secret words");
        QTest::keyClick(bar(tabView()), Qt::Key_Return);
        QTest::qWait(200);
        app->httpRequests.removeIf([](const QString& request) {
            return request.startsWith("CONNECT events.7tv.io");  // Retried every 5 seconds
        });
        QVERIFY2(app->httpRequests.isEmpty(), qPrintable(app->httpRequests.join('\n')));
    }
    void filterTabCanBeDraggedNextToAChat() {
        const int filter = openTab("from:anna");
        auto* manager = ChatTabManager::instance();
        const int chatTab = manager->tabIdAtPosition(0);
        manager->setActiveTab(chatTab);
        finishDeletes();
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QTRY_VERIFY(pane && pane->isVisible());
        QVERIFY(DesktopTestHarness::drag(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), filter), {15, 10},
                                         pane, {pane->width() - 6, pane->height() / 2}));
        QTRY_VERIFY(!manager->tab(filter));
        QTRY_VERIFY(tabView());
        app->publish("alpha", "hello", "m1", "Anna");
        QTRY_COMPARE(count(tabView()), 1);
    }
    void clickedMessagesJumpToTheirChat() {
        app->open("bravo");
        app->publish("alpha", "target", "target", "Anna");
        QTRY_COMPARE(ChatConnectionManager::instance()->messages({PlatformType::Twitch, "alpha", 0}).size(), 1);
        const int filter = openTab("target");
        emit tabView()->findChild<ChatPaintView*>()->messageClicked("target");
        QVERIFY(app->tabs()->currentTabId() != filter);
        QCOMPARE(ChatTabManager::instance()->activeTab()->mainView().channel.channelId, QString("alpha"));
        QTest::qWait(80);  // The jump outlives the view it started in

        for (int i = 0; i < 100; ++i) app->publish("alpha", QString("filler %1").arg(i), {}, "Bob");
        QTRY_COMPARE(chat()->messageCount(), 101);
        auto* scrollBar = chat()->findChild<QScrollBar*>();
        QCOMPARE(scrollBar->value(), scrollBar->maximum());
        QVERIFY(chat()->scrollToMessage("target"));
        QCOMPARE(scrollBar->value(), 0);
        QVERIFY(!chat()->scrollToMessage("gone"));
    }
    void clickedMessagesJumpInsideAWindow() {
        const ConnectionKey alpha{PlatformType::Twitch, "alpha", 0};
        app->publish("alpha", "target", "target", "Anna");
        QTRY_COMPARE(ChatConnectionManager::instance()->messages(alpha).size(), 1);
        app->open("bravo");  // Else alpha is already visible in the main window
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(ViewKey::chat(alpha), "alpha");
        window->openView(query("target").view(), {});
        QTRY_VERIFY(tabView(window));
        const int mainTab = app->tabs()->currentTabId();
        emit tabView(window)->findChild<ChatPaintView*>()->messageClicked("target");
        auto* bar = window->tabChatWidget()->tabBar();
        QCOMPARE(bar->viewForTab(bar->currentTabId()), ViewKey::chat(alpha));
        finishDeletes();
        QVERIFY(ChatPane::findVisible(alpha, window) && ChatPane::findVisible(alpha, window)->window() == window);
        QCOMPARE(app->tabs()->currentTabId(), mainTab);
        QTest::qWait(80);
        window->close();
    }
    void emotesThatLoadLater() {
        app->publish("alpha", "look catJAM", "m1", "Anna");
        openTab("from:anna");
        QTRY_COMPARE(count(tabView()), 1);
        const auto fragments = [] {
            return LiveFilters::instance()->get("from:anna")->matches().first().message.fragments();
        };
        QCOMPARE(fragments().size(), size_t(1));
        auto* cache = EmoteCache::instance();
        QVERIFY(QMetaObject::invokeMethod(cache, "on7TVEmoteAdded", Qt::DirectConnection, Q_ARG(QString, "alpha"),
            Q_ARG(Emote, Emote("e1", "catJAM", EmoteProvider::SevenTV, QUrl("https://emotes.test/1")))));
        const auto guard = qScopeGuard([=] {
            QMetaObject::invokeMethod(cache, "on7TVEmoteRemoved", Qt::DirectConnection, Q_ARG(QString, "alpha"), Q_ARG(QString, "e1"));
        });
        emit cache->channelEmotesLoaded("alpha");
        QCOMPARE(fragments().size(), size_t(2));
        QCOMPARE(fragments().back().type, FragmentType::Emote);
    }
    void takesInMessagesRestoredFromTheLog() {
        app->clear();
        QTRY_VERIFY(ChatConnectionManager::instance()->allConnectionKeys().isEmpty());
        auto* settings = SettingsManager::instance();
        for (const QString channel : {"delta", "echo"}) {
            QVERIFY(QDir().mkpath(m_logs.path() + "/twitch/" + channel));
            QFile file(m_logs.path() + "/twitch/" + channel + "/" + QDate::currentDate().toString("yyyy-MM-dd") + ".txt");
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[00:00:01] Anna: old " + channel.toUtf8() + "\n[00:00:02] Bob: other\n");
        }
        settings->setEnableChatLogging(true);
        const auto guard = qScopeGuard([=] { settings->setEnableChatLogging(false); });
        openTab("from:anna");  // Open before the chats are, as after a restart
        app->open("delta");
        app->open("echo");
        const auto matches = [] { return LiveFilters::instance()->get("from:anna")->matches(); };
        const int filter = openTab("from:anna");
        QTRY_COMPARE(matches().size(), 2);
        QCOMPARE(count(tabView()), 2);
        QVERIFY(matches()[0].message.id() != matches()[1].message.id());
        for (const auto& match : matches()) QVERIFY(!match.message.isRestored());  // No divider in between
        QCOMPARE(LiveFilters::instance()->get("from:anna")->since().time(), QTime(0, 0, 1));
        // A chat that is opened again restores the same messages
        const int other = app->open("foxtrot");
        for (const QString channel : {"delta", "echo"}) {
            const auto tabs = ChatTabManager::instance()->findVisibleTabs(ViewKey::chat({PlatformType::Twitch, channel, 0}));
            for (int id : tabs) ChatTabManager::instance()->closeTab(id);
        }
        QTRY_COMPARE(ChatConnectionManager::instance()->allConnectionKeys().size(), 1);
        app->open("delta");
        QTRY_COMPARE(ChatConnectionManager::instance()->messages({PlatformType::Twitch, "delta", 0}).size(), 2);
        QTest::qWait(50);
        QCOMPARE(matches().size(), 2);
        app->open("echo");
        QTRY_COMPARE(ChatConnectionManager::instance()->messages({PlatformType::Twitch, "echo", 0}).size(), 2);
        ChatTabManager::instance()->closeTab(other);
        // Same as for a filter that starts now
        ChatTabManager::instance()->closeTab(filter);
        QTest::qWait(10);
        openTab("from:anna");
        QCOMPARE(matches().size(), 2);
    }
    void floatingFilterMovesAndCloses() {
        auto* window = openWindow("from:anna");
        const QPoint start = window->pos();
        const auto send = [&](QEvent::Type type, const QPoint& local) {
            QMouseEvent event(type, local, window->mapToGlobal(local), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &event);
        };
        send(QEvent::MouseButtonPress, {60, 10});
        send(QEvent::MouseMove, {40, 25});
        QCOMPARE(window->pos(), start + QPoint(-20, 15));
        send(QEvent::MouseButtonRelease, {60, 10});
        send(QEvent::MouseMove, {0, 0});
        QCOMPARE(window->pos(), start + QPoint(-20, 15));
        send(QEvent::MouseButtonPress, {60, 200});  // Only the header moves it
        send(QEvent::MouseMove, {0, 0});
        QCOMPARE(window->pos(), start + QPoint(-20, 15));
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(windows().isEmpty());
    }
    void showsTheMessagesAroundFromTheLog() {
        auto* settings = SettingsManager::instance();
        auto* connections = ChatConnectionManager::instance();
        const ConnectionKey key{PlatformType::Twitch, "alpha", 0};
        openTab("from:anna");
        app->publish("alpha", "not logged", "n1", "Anna");
        QTRY_COMPARE(count(tabView()), 1);
        auto* list = tabView()->findChild<ChatPaintView*>();
        emit list->contextClicked("n1");
        QCOMPARE(count(tabView()), 1);  // Nothing to show without logs
        QVERIFY(QToolTip::text().contains("chat logging"));

        settings->setEnableChatLogging(true);
        const auto guard = qScopeGuard([=] { settings->setEnableChatLogging(false); });
        for (int i = 0; i < 15; ++i) app->publish("alpha", QString("before %1").arg(i), {}, "Bob");
        app->publish("alpha", "target", "target", "Anna");
        for (int i = 0; i < 15; ++i) app->publish("alpha", QString("after %1").arg(i), {}, "Bob");
        // Enough rows to scroll with the context, whatever the size of the font
        for (int i = 0; i < 30; ++i) app->publish("alpha", QString("more %1").arg(i), {}, "Anna");
        QTRY_COMPARE(connections->messages(key).size(), 62);
        QTRY_COMPARE(count(tabView()), 32);
        QTest::qWait(50);
        list->findChild<QScrollBar*>()->setValue(0);
        auto* button = contextButton(list, list->findMessages("target").first().y + 3);
        button->click();
        QCOMPARE(count(tabView()), 52);
        QCOMPARE(button->toolTip(), QString("Hide the messages around this one"));  // Still on the same row
        app->publish("alpha", "live goes on", "later", "Anna");
        QTRY_COMPARE(count(tabView()), 53);
        emit list->contextClicked("target");
        QCOMPARE(count(tabView()), 33);
    }
    void mentionAndLogSearch() {
        app->clear();
        const int account = app->addAccount("writer");
        const ConnectionKey key{PlatformType::Twitch, "alpha", account};
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        auto* window = openWindow("from:Anna in:alpha", key);
        click(window, "filterMention");
        auto* input = app->window()->findChild<EmoteTextEdit*>();
        QCOMPARE(input->toPlainText(), QString("@Anna "));
        bar(window)->setText("from:Anna from:Bob");
        QTest::keyClick(bar(window), Qt::Key_Return);
        QVERIFY(window->findChild<QPushButton*>("filterMention")->isHidden());  // Not for one user
        QVERIFY(window->findChild<QPushButton*>("filterCopy")->isHidden());

        click(window, "filterSearchLogs");
        QCOMPARE(ChatTabManager::instance()->activeTab()->mainView(), MessageQuery("from:Anna from:Bob").view());
    }
    void shortcutsOpenAFilterAndASearch() {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        for (QWidget* target : {static_cast<QWidget*>(app->window()), static_cast<QWidget*>(window)}) {
            QApplication::setActiveWindow(target);
            QTest::keyClick(target, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_VERIFY(tabView(target));
            QTest::keyClick(target, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
            const auto hasSearch = [&]() {
                finishDeletes();
                for (auto* view : target->findChildren<HistoryView*>())
                    if (view->isVisible()) return true;
                return false;
            };
            QTRY_VERIFY(hasSearch());
        }
        window->close();
    }
};
QTEST_MAIN(TestFilter)
#include "test_filter.moc"
