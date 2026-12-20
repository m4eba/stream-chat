#include <QtTest>
#include <QLabel>
#include <QLineEdit>
#include <QJsonArray>
#include <QListWidget>
#include <QMovie>
#include <QScrollBar>
#include <QSqlQuery>
#include "database/database.h"
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/window_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"
#include "ui/chat/message_layout_element.h"
#include "ui/chat_window.h"
#include "ui/search/history_view.h"
#include "ui/split/split_pane.h"

class TestHistorySearch : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    QTemporaryDir m_logs;

    static MessageQuery query(const QString& input) { return MessageQuery(input); }
    HistoryView* view(QWidget* window = nullptr) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        for (auto* view : (window ? window : app->window())->findChildren<HistoryView*>())
            if (view->isVisible()) return view;
        return nullptr;
    }
    static int resultCount(HistoryView* view) { return view->findChild<ChatPaintView*>()->messageCount(); }
    static QStringList suggestions(HistoryView* view) {
        auto* list = view->findChild<QListWidget*>("searchSuggestions");
        QStringList texts;
        for (int row = 0; list->isVisible() && row < list->count(); ++row) texts.append(list->item(row)->text());
        return texts;
    }
    QLabel* tabIcon(int id) {
        return DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id)->findChild<QLabel*>("tabViewIcon");
    }

    // Moves the mouse over a row and returns the button that shows up there
    static QPushButton* contextButton(ChatPaintView* list, int y) {
        QMouseEvent move(QEvent::MouseMove, QPointF(60, y), list->mapToGlobal(QPointF(60, y)),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(list, &move);
        return list->findChild<QPushButton*>("contextButton");
    }

private slots:
    void initTestCase() {
        app = std::make_unique<DesktopTestHarness>();
        for (const QString channel : {"alpha", "bravo"}) {
            QDir().mkpath(m_logs.path() + "/twitch/" + channel);
            QFile file(m_logs.path() + "/twitch/" + channel + "/2026-03-01.txt");
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[10:00:00] Anna: hello " + channel.toUtf8() + "\n[10:00:01] Bob: hello everyone\n");
        }
        SettingsManager::instance()->setChatLogPath(m_logs.path());
        SettingsManager::instance()->setRawLogPath(m_logs.path() + "/raw");
    }
    void cleanup() { SettingsManager::instance()->setTabCloseHides(false); app->clear(); }

    void tabShowsIconAndFollowsTheQuery() {
        const int chat = app->open("alpha");
        const int id = ChatTabManager::instance()->openView(query("").view());
        auto* bar = app->tabs()->tabBar();
        QCOMPARE(bar->currentTabId(), id);
        QCOMPARE(bar->tabName(id), QString("Search"));
        QTRY_VERIFY(tabIcon(id)->isVisible());
        QVERIFY(tabIcon(chat)->isHidden());

        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        QTRY_COMPARE(app->window()->focusWidget(), edit);  // No window manager, so no active window
        QTest::keyClicks(edit, "hello everyone in this chat");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(bar->tabName(id), query("hello everyone in this chat").shortTitle());
        QVERIFY(bar->tabName(id).endsWith(QChar(0x2026)));
        QVERIFY(DesktopTestHarness::tabHandle(bar, id)->toolTip().contains("hello everyone in this chat"));
        QCOMPARE(ChatTabManager::instance()->tab(id)->mainView(), query("hello everyone in this chat").view());
        // A search is neither a channel nor a connection
        QCOMPARE(ChannelStore::instance()->channels().size(), 1);
        QCOMPARE(ChatConnectionManager::instance()->allConnectionKeys().size(), 1);
    }
    void speechHasAnIconInsteadOfAName() {
        const QString folder = m_logs.path() + "/transcripts";
        SettingsManager::instance()->setTranscriptLogPath(folder);
        QVERIFY(QDir().mkpath(folder + "/twitch/alpha"));
        for (const auto& [name, text] : {std::pair{"", "hola a todos"}, std::pair{"-english", "hi everyone"}}) {
            QFile file(folder + "/twitch/alpha/2026-03-01-stream" + name + ".txt");
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray("[10:00:00.500] ") + text + "\n");
        }
        ChatTabManager::instance()->openView(query("everyone in:alpha").view());
        QTRY_COMPARE(resultCount(view()), 2);
        QVERIFY(view()->findChild<QLabel*>("queryStatus")->text().startsWith(QString::fromUtf8("2 results \u00B7 1 said in the stream")));

        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        edit->setFocus();
        edit->selectAll();
        QTest::keyClicks(edit, "type:");
        QCOMPARE(suggestions(view()), QStringList({"type:speech", "type:chat"}));
        QTest::keyClicks(edit, "s");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("type:speech "));
        QTRY_COMPARE(resultCount(view()), 1);
        edit->setText("type:speech from:anna");
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_VERIFY(view()->findChild<QLabel*>("queryEmpty")->text().contains("no names"));

        ChatMessage speech("s", {}, {}, "LUL", PlatformType::Twitch);
        speech.setMessageType(MessageType::Speech);
        speech.setTranslation("laughing");
        MessageLayout layout(speech);
        layout.layout(400, 28, 10, true, false);
        QCOMPARE(layout.badgeElements().size(), 1);
        for (const auto* element : layout.elements()) QVERIFY(!dynamic_cast<const UsernameLayoutElement*>(element));
        QVERIFY(layout.contains("laugh"));
    }
    void searchBarOffersFiltersAndChannels() {
        ChatTabManager::instance()->openView(query("").view());
        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        auto* list = view()->findChild<QListWidget*>("searchSuggestions");
        QTRY_COMPARE(app->window()->focusWidget(), edit);
        QTest::mouseClick(edit, Qt::LeftButton);
        QCOMPARE(suggestions(view()), QStringList({"from:", "mentions:", "in:", "type:", "during:", "after:", "before:"}));

        QTest::keyClicks(edit, "hello");
        QVERIFY(suggestions(view()).isEmpty());
        QTest::keyClicks(edit, " i");
        QCOMPARE(suggestions(view()), QStringList({"in:"}));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
        QCOMPARE(edit->text(), QString("hello in:"));
        QCOMPARE(suggestions(view()), QStringList({"in:alpha", "in:bravo"}));
        QTest::keyClicks(edit, "RAV");  // Anywhere in the name
        QCOMPARE(suggestions(view()), QStringList({"in:bravo"}));
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("hello in:bravo "));
        QVERIFY(suggestions(view()).isEmpty());
        QTRY_COMPARE(resultCount(view()), 2);

        // Only the arrow keys pick a filter, Return just searches
        QTest::keyClicks(edit, "f");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("hello in:bravo f"));
        QTRY_VERIFY(view()->findChild<QLabel*>("queryEmpty")->isVisible());
        QTest::keyClicks(edit, "r");
        QTest::keyClick(edit, Qt::Key_Tab);
        QCOMPARE(edit->text(), QString("hello in:bravo from:"));
        QTest::keyClicks(edit, "nn");
        QCOMPARE(suggestions(view()), QStringList({"from:nn", "from:*nn*"}));
        QTest::keyClick(edit, Qt::Key_Down);
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("hello in:bravo from:*nn* "));
        QTRY_COMPARE(resultCount(view()), 1);

        QTest::mouseClick(edit, Qt::LeftButton);
        QVERIFY(!suggestions(view()).isEmpty());
        QTest::keyClick(edit, Qt::Key_Escape);
        QVERIFY(suggestions(view()).isEmpty());
    }
    void suggestsDates() {
        ChatTabManager::instance()->openView(query("").view());
        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        QTest::mouseClick(edit, Qt::LeftButton);
        QTest::keyClicks(edit, "during:");
        const auto offered = suggestions(view());
        QCOMPARE(offered.mid(0, 5), QStringList({"during:today", "during:yesterday", "during:24h", "during:7d", "during:30d"}));
        QCOMPARE(offered.size(), 6);  // And how to write a date
        QTest::keyClicks(edit, "to");
        QCOMPARE(suggestions(view()).first(), QString("during:today"));
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(edit->text(), QString("during:today "));
        QTest::keyClicks(edit, "after:2026-03-01");
        QVERIFY(suggestions(view()).isEmpty());  // Complete
    }
    void newSearchStartsAtTheNewestResult() {
        QDir().mkpath(m_logs.path() + "/twitch/india");
        QFile file(m_logs.path() + "/twitch/india/2026-03-01.txt");
        QVERIFY(file.open(QIODevice::WriteOnly));
        for (int i = 0; i < 200; ++i)
            file.write(QString("[10:%1:%2] Anna: scrolltest %3\n").arg(i / 60, 2, 10, QChar('0')).arg(i % 60, 2, 10, QChar('0'))
                           .arg(i % 2 ? "odd" : "even").toUtf8());
        file.close();
        ChatTabManager::instance()->openView(query("scrolltest odd").view());
        QTRY_COMPARE(resultCount(view()), 100);
        auto* scrollBar = view()->findChild<ChatPaintView*>()->findChild<QScrollBar*>();
        QTRY_VERIFY(scrollBar->maximum() > 0);
        scrollBar->setValue(0);
        QTest::qWait(50);
        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        edit->setText("scrolltest");
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_COMPARE(resultCount(view()), 200);
        QTRY_COMPARE(scrollBar->value(), scrollBar->maximum());
    }
    void badgesOfTheRawLog() {
        const auto write = [&](const QString& path, const QByteArray& content) {
            const QString full = m_logs.path() + "/raw/" + path;
            QVERIFY(QDir().mkpath(QFileInfo(full).path()));
            QFile file(full);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(content + '\n');
        };
        const QString images = "http://127.0.0.1:" + QString::number(QUrl(qEnvironmentVariable("STREAMCHAT_PROXY_URL")).port()) + "/badge-images/";
        write("twitch/golf/2026-03-01.txt", "@id=g1;badges=vip/1;display-name=Anna;tmi-sent-ts=1772366400000 "
                                            ":anna!anna@localhost PRIVMSG #golf :badgetest one");
        const QJsonObject sender{{"id", 1}, {"username", "Cleo"}, {"identity", QJsonObject{{"badges", QJsonArray{
            QJsonObject{{"type", "subscriber"}, {"count", 3}}}}}}};
        const QJsonObject data{{"id", "h1"}, {"content", "badgetest two"}, {"created_at", "2026-03-01T12:00:00Z"}, {"sender", sender}};
        write("kick/hotel/2026-03-01.jsonl", QJsonDocument(QJsonObject{{"event", "App\\Events\\ChatMessageEvent"}, {"data", data}})
                                                 .toJson(QJsonDocument::Compact));
        QSqlQuery insert(Database::instance()->db());
        insert.prepare("INSERT INTO kick_channel_cache (channel_name, chatroom_id, channel_id, broadcaster_user_id, subscriber_badges) "
                       "VALUES ('Hotel', '1', '2', '3', ?)");
        insert.addBindValue(QString(R"([{"months":1,"badge_image":{"src":"%1hotel"}}])").arg(images));
        QVERIFY(insert.exec());

        ChatTabManager::instance()->openView(query("badgetest").view());
        QTRY_COMPARE(resultCount(view()), 2);
        const auto isRequested = [&](const QString& image) {
            return !app->httpRequests.filter("/badge-images/" + image).isEmpty();
        };
        QTRY_VERIFY(isRequested("hotel"));
        QTRY_VERIFY(isRequested("vip"));  // Twitch badges load after the search
    }
    void unfinishedFiltersDontSearch() {
        ChatTabManager::instance()->openView(query("hello").view());
        QTRY_COMPARE(resultCount(view()), 4);
        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        edit->setCursorPosition(5);
        QTest::keyClicks(edit, " in:br");
        QTest::qWait(700);  // Longer than the pause that starts a search
        QCOMPARE(resultCount(view()), 4);
        QTest::keyClicks(edit, " ");
        QTRY_COMPARE(resultCount(view()), 0);
    }
    void searchesAndFilters() {
        ChatTabManager::instance()->openView(query("hello").view());
        QTRY_COMPARE(resultCount(view()), 4);
        QVERIFY(view()->findChild<QLabel*>("queryStatus")->text().contains("no emotes"));
        emit view()->findChild<ChatPaintView*>()->usernameClicked("Anna", {});
        QCOMPARE(view()->findChild<QLineEdit*>("searchBar")->text(), QString("hello from:Anna"));
        QTRY_COMPARE(resultCount(view()), 2);

        ChatTabManager::instance()->openView(query("hello during:24h").view());
        auto* empty = view()->findChild<QLabel*>("queryEmpty");
        QTRY_COMPARE(empty->text(), QString("No messages found."));
        ChatTabManager::instance()->openView(query("hello after:someday").view());
        QTRY_VERIFY(view()->findChild<QLabel*>("queryEmpty")->text().contains("\"someday\" is not a date"));
    }
    void showsTheMessagesAround() {
        QDir().mkpath(m_logs.path() + "/twitch/delta");
        QFile file(m_logs.path() + "/twitch/delta/2026-03-01.txt");
        QVERIFY(file.open(QIODevice::WriteOnly));
        for (int i = 0; i < 100; ++i)
            file.write(QString("[12:%1:00] Cleo: %2 %3\n").arg(i / 2, 2, 10, QChar('0')).arg(i == 50 || i == 53 ? "needle" : "hay").arg(i).toUtf8());
        file.close();
        ChatTabManager::instance()->openView(query("needle in:delta").view());
        QTRY_COMPARE(resultCount(view()), 2);
        auto* list = view()->findChild<ChatPaintView*>();
        QTest::qWait(50);
        auto* button = contextButton(list, 8);
        QVERIFY(button->isVisible());
        QVERIFY(button->geometry().contains(button->x() + 1, 8));
        button->click();
        QCOMPARE(resultCount(view()), 21);  // 40 to 60, with the other result in it
        QTest::qWait(50);

        // The first row is context now, and has more above
        contextButton(list, 8)->click();
        QCOMPARE(resultCount(view()), 31);
        emit list->contextClicked("not there");
        QCOMPARE(resultCount(view()), 31);

        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(list, &leave);
        QVERIFY(button->isHidden());
        emit view()->findChild<ChatPaintView*>()->usernameClicked("Cleo", {});  // A new query starts over
        QTRY_COMPARE(resultCount(view()), 2);
    }
    void searchTabCanBeDraggedNextToAChat() {
        const int search = ChatTabManager::instance()->openView(query("hello").view());
        const int chat = app->open("alpha");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QTRY_VERIFY(pane && pane->isVisible());
        QVERIFY(DesktopTestHarness::drag(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), search), {15, 10},
                                         pane, {pane->width() - 6, pane->height() / 2}));
        auto* manager = ChatTabManager::instance();
        QTRY_VERIFY(!manager->tab(search));
        const auto tree = manager->tab(chat)->splitTree;
        const auto* added = tree.node(tree.node(tree.rootId())->childB);
        QCOMPARE(added->view, query("hello").view());
        QTRY_VERIFY(view());
        QTRY_COMPARE(resultCount(view()), 4);
        QVERIFY(tabIcon(chat)->isHidden());  // Still a chat tab

        // And back: a chat dropped on the search results splits that pane
        const int bravo = app->open("bravo");
        manager->setActiveTab(chat);
        auto* results = view()->findChild<ChatPaintView*>();
        QVERIFY(DesktopTestHarness::drag(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), bravo), {15, 10},
                                         results, {results->width() / 2, results->height() - 6}));
        QTRY_COMPARE(manager->tab(chat)->splitTree.allLeaves().size(), 3);
    }
    void draggingAcrossAFieldDoesNotTypeIntoIt() {
        const int search = ChatTabManager::instance()->openView(query("hello").view());
        const int chat = app->open("alpha");
        ChatTabManager::instance()->setActiveTab(search);
        auto* edit = view()->findChild<QLineEdit*>("searchBar");
        QVERIFY(DesktopTestHarness::drag(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), chat), {15, 10},
                                         edit, {edit->width() / 2, edit->height() / 2}));
        QTRY_COMPARE(ChatTabManager::instance()->tab(search)->splitTree.allLeaves().size(), 2);
        QTRY_VERIFY(view());
        QCOMPARE(view()->findChild<QLineEdit*>("searchBar")->text(), QString("hello"));
    }
    void closingNeverHidesASearch() {
        SettingsManager::instance()->setTabCloseHides(true);
        const int id = ChatTabManager::instance()->openView(query("hello").view());
        emit app->tabs()->tabCloseRequested(id);
        QVERIFY(!ChatTabManager::instance()->tab(id));
    }
    void sameSearchIsShownAgain() {
        const int id = ChatTabManager::instance()->openView(query("hello").view());
        app->open("alpha");
        QCOMPARE(ChatTabManager::instance()->openView(query("hello").view()), id);
        QCOMPARE(app->tabs()->currentTabId(), id);
    }
    void detachedWindow() {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(query("hello").view(), {});
        QTRY_VERIFY(view(window));
        QTRY_COMPARE(resultCount(view(window)), 4);
        auto* edit = view(window)->findChild<QLineEdit*>("searchBar");
        edit->setText("bravo");
        QTest::keyClick(edit, Qt::Key_Return);
        auto* bar = window->tabChatWidget()->tabBar();
        QCOMPARE(bar->tabName(bar->currentTabId()), QString("bravo"));

        window->saveState();
        ChatWindow restored(window->windowId());
        restored.restoreState();
        restored.show();
        QTRY_VERIFY(view(&restored));
        QCOMPARE(view(&restored)->findChild<QLineEdit*>("searchBar")->text(), QString("bravo"));
        QTRY_COMPARE(resultCount(view(&restored)), 1);
    }
    void resultsOutliveATabSwitch() {
        auto* manager = ChatTabManager::instance();
        const int id = manager->openView(query("hello").view());
        QTRY_COMPARE(resultCount(view()), 4);
        app->open("alpha");
        QVERIFY(!view());
        manager->setActiveTab(id);
        QCOMPARE(resultCount(view()), 4);  // Right away, so without another search
        const std::weak_ptr<SearchSession> session = SearchSession::get("hello");
        QVERIFY(!session.expired());
        manager->closeTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(session.expired());
    }
    void aWindowTabFollowsWhatItsPaneShows() {
        const ConnectionKey alpha{PlatformType::Twitch, "alpha", 0};
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(query("hello").view(), {});
        auto* bar = window->tabChatWidget()->tabBar();
        auto* panes = window->tabChatWidget()->splitContainer();
        const int id = bar->currentTabId();
        const auto replaceWith = [&](const ViewKey& next, const QString& name) {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // Panes of the tab before
            emit panes->findChild<SplitPane*>()->replaceRequested(panes->splitTree().rootId(), {next, name});
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        };
        const auto chats = [] { return ChatConnectionManager::instance()->allConnectionKeys(); };
        replaceWith(ViewKey::chat(alpha), "alpha");
        QCOMPARE(bar->tabName(id), QString("alpha"));
        // Connected while another tab is shown, like any chat
        window->openView(query("bravo").view(), {});
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(chats(), QList<ConnectionKey>{alpha});
        QVERIFY(window->activateTabWith(ViewKey::chat(alpha)));
        replaceWith(query("hello").view(), {});
        QVERIFY(chats().isEmpty());
        QCOMPARE(bar->tabName(id), QString("hello"));
        window->close();
    }
    void aTabMovesToAWindowWithAllItsPanes() {
        auto* manager = ChatTabManager::instance();
        const int id = manager->openView(query("hello").view());
        manager->addPaneToTab(id, ViewKey::chat({PlatformType::Twitch, "alpha", 0}), "alpha",
                              manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        const auto views = manager->tab(id)->splitTree.views();
        QCOMPARE(views.size(), 2);
        emit app->tabs()->tabDroppedOutside(id, views.first(), {}, {50, 50});
        QVERIFY(!manager->tab(id));
        auto* window = WindowManager::instance()->windows().last();
        QCOMPARE(window->tabChatWidget()->splitContainer()->splitTree().views(), views);
        window->close();
    }
    void equalSearchesAreEditedOnTheirOwn() {
        auto* manager = ChatTabManager::instance();
        auto* window = WindowManager::instance()->createWindow();
        window->openView(query("hello").view(), {});
        window->saveState();
        const int id = manager->openView(query("hello").view());
        ChatWindow restored(window->windowId());
        restored.restoreState();
        restored.show();
        QTRY_VERIFY(view(&restored));
        auto* edit = view(&restored)->findChild<QLineEdit*>("searchBar");
        edit->setText("bravo");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(manager->tab(id)->mainView(), query("hello").view());
        window->close();
    }
    void ownTwitchMessagesAreLogged() {
        auto* settings = SettingsManager::instance();
        settings->setEnableChatLogging(true);
        const auto guard = qScopeGuard([=] { settings->setEnableChatLogging(false); });
        const int me = app->addAccount("me"), second = app->addAccount("second");
        const auto log = [&] {
            QFile file(m_logs.path() + "/twitch/charlie/" + QDate::currentDate().toString("yyyy-MM-dd") + ".txt");
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        auto* manager = ChatTabManager::instance();
        const ConnectionKey key{PlatformType::Twitch, "charlie", me};
        app->open("charlie", me);
        manager->sendMessage(key, "too early");  // Not connected yet, so never sent
        QTRY_VERIFY(app->connected("charlie", me));
        manager->sendMessage(key, "my message");
        manager->sendReply(key, "my reply", "abc-1");
        QVERIFY(!log().contains("too early"));
        QCOMPARE(log().count("] me: my message\n"), 1);
        QCOMPARE(log().count("] me: my reply\n"), 1);

        manager->openView(query("my").view());
        QTRY_COMPARE(resultCount(view()), 2);

        // Twitch sends it to the other connection, which logs it
        app->open("charlie", second);
        QTRY_VERIFY(app->connected("charlie", second));
        manager->sendMessage(key, "seen twice");
        QVERIFY(!log().contains("seen twice"));
        app->publish("charlie", "seen twice", "real-id", "me");
        QTRY_COMPARE(log().count("] me: seen twice\n"), 1);
    }
};
QTEST_MAIN(TestHistorySearch)
#include "test_history_search.moc"
