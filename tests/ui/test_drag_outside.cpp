#include <QtTest>
#include <QProcess>
#include "helpers/desktop_test_harness.h"
#include "emotes/emote_cache.h"
#include "services/window_manager.h"
#include "ui/chat_window.h"
#include "ui/player/player_cell_widget.h"
#include "ui/player/stream_player_window.h"
#include "ui/split/split_pane.h"

// Drags that end outside the windows of the app: on the empty desktop, or on another program that takes or refuses them
class TestDragOutside : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    std::unique_ptr<QProcess> foreign;
    const QRect outside{1100, 660, 400, 300};
    const QPoint dropPos = outside.center();

    static Channel channel(const QString& name) { return Channel(name, name, name, PlatformType::Kick); }
    static ViewKey chat(const QString& name) { return ViewKey::chat({PlatformType::Twitch, name, 0}); }
    static QList<ChatWindow*> chatWindows() { return WindowManager::instance()->windows(); }
    static QList<StreamPlayerWindow*> playerWindows() { return StreamPlayerManager::instance()->windows(); }

    static void addTargets()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("desktop") << "";
        QTest::newRow("program that moves it") << "move";
        QTest::newRow("program that copies it") << "copy";
        QTest::newRow("program that refuses it") << "refuse";
    }
    void showTarget()
    {
        QFETCH(QString, target);
        if (target.isEmpty()) return;
        foreign = std::make_unique<QProcess>();
        foreign->start(FOREIGN_DROP_TARGET, {target, QString::number(outside.x()), QString::number(outside.y()),
                                             QString::number(outside.width()), QString::number(outside.height())});
        QByteArray output;
        QTRY_VERIFY((output += foreign->readAll()).contains("ready"));
        QTest::qWait(200);
    }
    bool dropOutside(QWidget* handle, const QPoint& from, bool cancel = false)
    {
        const bool done = DesktopTestHarness::drag(handle, from, app->window(), app->window()->mapFromGlobal(dropPos), cancel);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return done;
    }
    int openSplit(const ViewKey& second)
    {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, second, "bravo", manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        manager->setActiveTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return id;
    }
    static SplitPane* pane(SplitContainer* container, const ViewKey& view)
    {
        for (auto* pane : container->findChildren<SplitPane*>())
            if (pane->view() == view) return pane;
        return nullptr;
    }
    static SplitPaneHeader* header(SplitContainer* container, const ViewKey& view)
    {
        auto* found = pane(container, view);
        return found ? found->findChild<SplitPaneHeader*>() : nullptr;
    }
    SplitContainer* container() const { return app->tabs()->splitContainer(); }
    static QList<ViewKey> views(ChatWindow* window) { return window->tabChatWidget()->splitContainer()->splitTree().views(); }

    // A window with this many players side by side
    static StreamPlayerWindow* players(const QStringList& names)
    {
        StreamPlayerManager::instance()->openPlayer(channel(names.first()), PlatformType::Kick);
        auto* window = playerWindows().last();
        for (const QString& name : names.mid(1)) window->expandRight(channel(name), PlatformType::Kick);
        window->setGeometry(1040, 20, 520, 360);
        return window;
    }
    static QLabel* title(PlayerCellWidget* cell)
    {
        QTest::mouseMove(cell, cell->rect().center());
        QTest::qWait(30);
        return cell->findChild<QLabel*>("playerChannelLabel");
    }

private slots:
    void initTestCase()
    {
        app = std::make_unique<DesktopTestHarness>();
        app->window()->setGeometry(0, 0, 1000, 640);
    }
    void cleanup()
    {
        if (foreign) {
            foreign->kill();
            foreign->waitForFinished();
            foreign.reset();
        }
        app->clear();
    }

    void aPaneOpensInANewWindow_data() { addTargets(); }
    void aPaneOpensInANewWindow()
    {
        showTarget();
        const int id = openSplit(chat("bravo"));
        QVERIFY(dropOutside(header(container(), chat("bravo")), {20, 14}));
        QCOMPARE(chatWindows().size(), 1);
        QCOMPARE(views(chatWindows().first()), QList<ViewKey>{chat("bravo")});
        QVERIFY(chatWindows().first()->isVisible());
        QVERIFY((chatWindows().first()->pos() - dropPos).manhattanLength() < 20);
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.views(), QList<ViewKey>{chat("alpha")});
        QTRY_VERIFY(app->connected("bravo"));

        // Changes there stay there
        chatWindows().first()->close();
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.views(), QList<ViewKey>{chat("alpha")});
    }
    void aTabOpensInANewWindow_data() { addTargets(); }
    void aTabOpensInANewWindow()
    {
        showTarget();
        const int id = openSplit(chat("bravo"));
        QVERIFY(dropOutside(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id), {15, 10}));
        QCOMPARE(chatWindows().size(), 1);
        QCOMPARE(views(chatWindows().first()).size(), 2);
        QVERIFY(!ChatTabManager::instance()->tab(id));
    }
    void aPlayerPaneGoesOnInAPlayerWindow_data()
    {
        QTest::addColumn<bool>("byHeader");
        QTest::newRow("header") << true;
        QTest::newRow("channel name in the video") << false;
    }
    void aPlayerPaneGoesOnInAPlayerWindow()
    {
        QFETCH(bool, byHeader);
        const ViewKey video = ViewKey::video({PlatformType::Kick, "bravo", 0});
        const int id = openSplit(video);
        QPointer<PlayerCellWidget> cell(pane(container(), video)->findChild<PlayerCellWidget*>());
        QWidget* handle = byHeader ? static_cast<QWidget*>(header(container(), video)) : title(cell);
        QVERIFY(dropOutside(handle, byHeader ? QPoint(20, 14) : handle->rect().center()));
        QCOMPARE(playerWindows().size(), 1);
        QVERIFY(cell);
        QCOMPARE(playerWindows().first()->cellAt(0, 0), cell.data());
        QVERIFY(playerWindows().first()->geometry().contains(dropPos));
        QVERIFY(chatWindows().isEmpty());
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.views(), QList<ViewKey>{chat("alpha")});
    }
    void theOnlyPaneTakesItsTabAlong()
    {
        const int id = app->open("alpha");
        QVERIFY(dropOutside(header(container(), chat("alpha")), {20, 14}));
        QCOMPARE(chatWindows().size(), 1);
        QCOMPARE(views(chatWindows().first()), QList<ViewKey>{chat("alpha")});
        QVERIFY(!ChatTabManager::instance()->tab(id));

        // And from there into the next one
        QPointer<ChatWindow> first(chatWindows().first());
        first->move(20, 660);
        QTest::qWait(100);
        QVERIFY(dropOutside(header(first->tabChatWidget()->splitContainer(), chat("alpha")), {20, 14}));
        QTRY_VERIFY(!first);
        QCOMPARE(chatWindows().size(), 1);
        QCOMPARE(views(chatWindows().first()), QList<ViewKey>{chat("alpha")});
    }
    void escapeChangesNothing_data() { addTargets(); }
    void escapeChangesNothing()
    {
        showTarget();
        const int id = openSplit(chat("bravo"));
        const auto tree = ChatTabManager::instance()->tab(id)->splitTree.toJson();
        QVERIFY(dropOutside(header(container(), chat("bravo")), {20, 14}, true));
        QVERIFY(dropOutside(DesktopTestHarness::tabHandle(app->tabs()->tabBar(), id), {15, 10}, true));
        QVERIFY(ChatTabManager::instance()->tab(id));
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.toJson(), tree);
        QVERIFY(chatWindows().isEmpty());

        auto* source = players({"first", "second"});
        QVERIFY(QTest::qWaitForWindowExposed(source));
        const QRect geometry = source->geometry();
        QPointer<PlayerCellWidget> cell(source->cellAt(0, 1));
        auto* handle = title(cell);
        QVERIFY(dropOutside(handle, handle->rect().center(), true));
        QCOMPARE(playerWindows(), QList<StreamPlayerWindow*>{source});
        QCOMPARE(source->cellAt(0, 1), cell.data());
        QCOMPARE(source->geometry(), geometry);
    }
    void aTabOfAChatWindowStaysThere_data()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("program that moves it") << "move";
    }
    void aTabOfAChatWindowStaysThere()
    {
        showTarget();
        auto* window = WindowManager::instance()->createWindow({20, 660});
        window->openPane(chat("alpha"), "alpha");
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* bar = window->tabChatWidget()->tabBar();
        QVERIFY(dropOutside(DesktopTestHarness::tabHandle(bar, bar->currentTabId()), {15, 10}));
        QCOMPARE(chatWindows(), QList<ChatWindow*>{window});
        QCOMPARE(views(window), QList<ViewKey>{chat("alpha")});
    }
    void theNewWindowKeepsTheEmotesOfItsChat()
    {
        auto* cache = EmoteCache::instance();
        const int id = app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        QVERIFY(QMetaObject::invokeMethod(cache, "on7TVEmoteAdded", Qt::DirectConnection, Q_ARG(QString, "alpha"),
            Q_ARG(Emote, Emote("e1", "catJAM", EmoteProvider::SevenTV, QUrl("https://emotes.test/1")))));
        QVERIFY(dropOutside(header(container(), chat("alpha")), {20, 14}));
        QVERIFY(!ChatTabManager::instance()->tab(id));
        QCOMPARE(chatWindows().size(), 1);
        QVERIFY(!cache->findEmote("catJAM", "alpha").code().isEmpty());

        // Until nothing shows the chat any more
        QPointer<ChatWindow> window(chatWindows().first());
        window->close();
        QTRY_VERIFY(!window);
        QVERIFY(cache->getChannelEmotes("alpha").isEmpty());
    }
    void aPaneStillMovesToAnotherWindow()
    {
        const int id = openSplit(chat("bravo"));
        auto* target = WindowManager::instance()->createWindow(outside.topLeft());
        target->openPane(chat("charlie"), "charlie");
        target->show();
        QVERIFY(QTest::qWaitForWindowExposed(target));
        auto* destination = pane(target->tabChatWidget()->splitContainer(), chat("charlie"));
        QVERIFY(DesktopTestHarness::drag(header(container(), chat("bravo")), {20, 14}, destination,
                                         {destination->width() - 30, destination->height() / 2}));
        QCOMPARE(chatWindows().size(), 1);
        QCOMPARE(views(target).size(), 2);
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.views(), QList<ViewKey>{chat("alpha")});
    }
    void aPlayerOpensInANewWindow_data() { addTargets(); }
    void aPlayerOpensInANewWindow()
    {
        showTarget();
        auto* source = players({"first", "second"});
        QVERIFY(QTest::qWaitForWindowExposed(source));
        QPointer<PlayerCellWidget> staying(source->cellAt(0, 0));
        QPointer<PlayerCellWidget> moving(source->cellAt(0, 1));
        auto* handle = title(moving);
        QVERIFY(dropOutside(handle, handle->rect().center()));
        QCOMPARE(playerWindows().size(), 2);
        auto* window = playerWindows().last();
        QVERIFY(moving);  // The same one, so it just goes on
        QCOMPARE(window->cellAt(0, 0), moving.data());
        QVERIFY(window->geometry().contains(dropPos));
        QTRY_VERIFY(moving->isVisible());
        QCOMPARE(source->columns(), 1);
        QCOMPARE(source->cellAt(0, 0), staying.data());

        // Only the new window listens to it
        moving->findChild<QPushButton*>("closeButton")->click();
        QTRY_COMPARE(playerWindows(), QList<StreamPlayerWindow*>{source});
        QVERIFY(staying);
    }
    void theOnlyPlayerMovesWithItsWindow_data() { addTargets(); }
    void theOnlyPlayerMovesWithItsWindow()
    {
        showTarget();
        auto* source = players({"only"});
        QVERIFY(QTest::qWaitForWindowExposed(source));
        QPointer<PlayerCellWidget> cell(source->cellAt(0, 0));
        const QSize size = source->size();
        auto* handle = title(cell);
        QVERIFY(dropOutside(handle, handle->rect().center()));
        QCOMPARE(playerWindows(), QList<StreamPlayerWindow*>{source});
        QVERIFY(cell);
        QCOMPARE(source->cellAt(0, 0), cell.data());
        QCOMPARE(source->size(), size);
        QVERIFY(source->geometry().contains(dropPos));
    }
    // The last one, because the window manager moves the windows
    void aTitleBarIsNotOutside()
    {
        if (QStandardPaths::findExecutable("xfwm4").isEmpty() || QStandardPaths::findExecutable("dbus-run-session").isEmpty())
            QSKIP("Needs a window manager: xfwm4 and dbus-run-session");
        const int id = openSplit(chat("bravo"));
        QTemporaryDir home;
        QProcess manager;
        auto environment = QProcessEnvironment::systemEnvironment();
        for (const char* name : {"HOME", "XDG_RUNTIME_DIR"}) environment.insert(name, home.path());
        environment.insert("GIO_USE_VFS", "local");  // Starts no services for files
        for (const char* name : {"XDG_CONFIG_HOME", "XDG_CACHE_HOME", "SESSION_MANAGER"}) environment.remove(name);
        manager.setProcessEnvironment(environment);
        manager.start("dbus-run-session", {"xfwm4", "--compositor=off"});
        const auto guard = qScopeGuard([&manager] {
            manager.terminate();
            manager.waitForFinished();
        });
        QWidget* window = app->window();
        const auto hasTitleBar = [window] { return window->geometry().top() - window->frameGeometry().top() > 10; };
        for (int i = 0; i < 10 && !hasTitleBar(); ++i) {
            QTest::qWait(500);
            window->hide();  // Qt looks for the frame when it is shown
            window->show();
            QTest::qWait(300);
        }
        QVERIFY(hasTitleBar());
        QVERIFY(DesktopTestHarness::drag(header(container(), chat("bravo")), {20, 14}, window, {500, -8}));
        QVERIFY(chatWindows().isEmpty());
        QCOMPARE(ChatTabManager::instance()->tab(id)->splitTree.views().size(), 2);
        // The drop position is still outside
        QVERIFY(dropOutside(header(container(), chat("bravo")), {20, 14}));
        QCOMPARE(chatWindows().size(), 1);
    }
};
QTEST_MAIN(TestDragOutside)
#include "test_drag_outside.moc"
