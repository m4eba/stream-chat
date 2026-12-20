#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "database/database.h"
#include "services/view_types.h"
#include "services/window_manager.h"
#include "ui/chat_window.h"
#include "ui/split/split_pane.h"
#include <QDropEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QSettings>
#include <QSqlQuery>
#include <QTimer>

namespace {
// A view like the ones other features add: no chat, editable, with state to keep
class NotesSession : public QObject {
public:
    QString draft;
};

class NotesView : public PaneView {
public:
    NotesView(const ViewKey& key, QWidget* parent) : PaneView(parent), m_key(key) { setObjectName("notes"); }
    QList<QWidget*> headerWidgets() override
    {
        auto* icon = new QLabel("*");
        icon->setObjectName("notesIcon");
        return {icon};
    }
    QList<QWidget*> headerActions() override
    {
        QList<QWidget*> buttons;
        for (const char* name : {"notesPrint", "notesShare"}) {
            buttons.append(new QPushButton(name));
            buttons.last()->setObjectName(name);
        }
        return buttons;
    }
    void edit(const QString& topic)
    {
        m_key.argument = topic;
        emit keyChanged(m_key);
    }
    void finish() { emit closeRequested(); }

private:
    ViewKey m_key;
};

ViewKey notes(const QString& topic) { return {"notes", {}, topic}; }

std::shared_ptr<NotesSession> notesSession(const ViewKey& key)
{
    static QHash<ViewKey, std::weak_ptr<NotesSession>> sessions;
    auto session = sessions.value(key).lock();
    if (!session) sessions[key] = session = std::make_shared<NotesSession>();
    return session;
}
}

class TestViewTypes : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    ChatTabManager* manager() { return ChatTabManager::instance(); }
    SplitContainer* container() { return app->tabs()->splitContainer(); }
    NotesView* shownNotes()
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return dynamic_cast<NotesView*>(container()->findChild<PaneView*>("notes"));
    }
    static ConnectionKey channel(const QString& name) { return {PlatformType::Twitch, name, 0}; }
    static QList<ConnectionKey> connections() { return ChatConnectionManager::instance()->allConnectionKeys(); }
    // Opens the context menu of the tab and returns its entries
    QStringList menuOf(int tabId)
    {
        QStringList entries;
        QTimer::singleShot(50, this, [&entries]() {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu) return;
            for (const auto* action : menu->actions()) entries.append(action->text());
            menu->close();
        });
        auto* handle = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), tabId);
        emit handle->customContextMenuRequested({5, 5});
        return entries;
    }
    static bool dropOn(QWidget* target, QMimeData& mime)
    {
        QDragEnterEvent enter({target->width() - 5, 5}, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &enter);
        QDropEvent drop(QPointF(target->width() - 5, 5), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &drop);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return drop.isAccepted();
    }
    static QJsonObject savedTree(int tabId)
    {
        QSqlQuery query(Database::instance()->db());
        query.prepare("SELECT split_tree FROM tabs WHERE id = ?");
        query.addBindValue(tabId);
        if (!query.exec() || !query.next()) return {};
        return QJsonDocument::fromJson(query.value(0).toByteArray()).object();
    }

private slots:
    void initTestCase()
    {
        app = std::make_unique<DesktopTestHarness>();
        ViewType type;
        type.id = "notes";
        type.closeText = "Close these notes";
        type.title = [](const ViewKey& key, const QString&) { return "Notes: " + key.argument; };
        type.session = [](const ViewKey& key) { return notesSession(key); };
        type.create = [](const ViewKey& key, const QString&, QWidget* parent) -> PaneView* { return new NotesView(key, parent); };
        ViewTypes::add(type);
    }
    void cleanup() { app->clear(); }

    void aViewWithoutAChannelConnectsToNothing()
    {
        const auto channels = ChannelStore::instance()->channels().size();
        const int id = manager()->openView(notes("plans"));
        QVERIFY(shownNotes());
        QCOMPARE(app->tabs()->tabBar()->tabName(id), QString("Notes: plans"));
        QVERIFY(container()->findChild<QLabel*>("notesIcon")->isVisible());
        QCOMPARE(container()->findChild<QPushButton*>("paneClose")->toolTip(), QString("Close these notes"));
        for (const auto* name : {"paneLiveDot", "paneViewers"}) QVERIFY(!container()->findChild<QWidget*>(name)->isVisible());
        QVERIFY(connections().isEmpty());
        QCOMPARE(ChannelStore::instance()->channels().size(), channels);
    }
    void aViewAddsToBothSidesOfTheHeader()
    {
        manager()->openView(notes("plans"));
        QVERIFY(shownNotes());
        auto* close = container()->findChild<QPushButton*>("paneClose");
        auto* header = close->parentWidget();
        header->layout()->activate();
        QList<int> positions;
        for (const char* name : {"notesIcon", "notesPrint", "notesShare", "paneClose"})
            positions.append(header->findChild<QWidget*>(name)->x());
        QVERIFY(std::is_sorted(positions.begin(), positions.end()));
        QVERIFY(positions[0] < header->width() / 2 && positions[1] > header->width() / 2);
    }
    void openingAViewAgainGoesToItsTab()
    {
        const int first = manager()->openView(notes("plans"));
        const int other = manager()->openView(notes("ideas"));
        QVERIFY(first != other);
        QCOMPARE(manager()->openView(notes("plans")), first);
        QCOMPARE(app->tabs()->currentTabId(), first);
        QCOMPARE(manager()->tabCount(), 2);
    }
    void openingAChatCyclesThroughItsTabsAndFindsHiddenOnes()
    {
        const auto chat = ViewKey::chat(channel("alpha"));
        const int first = manager()->openTab(chat, "alpha");
        const int second = manager()->openTab(chat, "alpha");
        QCOMPARE(manager()->openView(chat, "alpha"), first);
        QCOMPARE(manager()->openView(chat, "alpha"), second);
        manager()->hideTab(first);
        manager()->hideTab(second);
        const int shown = manager()->openView(chat, "alpha");
        QVERIFY(shown == first || shown == second);
        QCOMPARE(manager()->tabCount(), 1);
    }
    void aHiddenVideoComesBackThroughItsChannel()
    {
        const int id = manager()->openTab(ViewKey::video(channel("alpha")), "alpha");
        manager()->hideTab(id);
        const auto* sidebar = ChannelStore::instance()->channel({PlatformType::Twitch, "alpha"});
        QVERIFY(sidebar && sidebar->hiddenAccountIds.contains(0));
        QCOMPARE(manager()->openView(ViewKey::chat(channel("alpha")), "alpha"), id);
        QVERIFY(sidebar->hiddenAccountIds.isEmpty());
    }
    void aVisibleVideoDoesNotStandInForTheChat()
    {
        const auto chat = ViewKey::chat(channel("alpha"));
        const int hidden = manager()->openTab(chat, "alpha");
        const int video = manager()->openTab(ViewKey::video(channel("alpha")), "alpha");
        manager()->hideTab(hidden);
        QCOMPARE(manager()->openView(chat, "alpha"), hidden);
        manager()->closeTab(hidden);
        const int opened = manager()->openView(chat, "alpha");
        QVERIFY(opened != video);
        QCOMPARE(manager()->tab(opened)->splitTree.views(), QList<ViewKey>{chat});
    }
    void emotesGoWithTheLastChat()
    {
        const auto isLoaded = [] { return EmoteCache::instance()->findEmote("Wave", "alpha").isValid(); };
        const auto load = [] {
            const Emote emote("wave", "Wave", EmoteProvider::SevenTV, QUrl());
            emit EmoteCache::instance()->findChild<SevenTVProvider*>()->emoteAdded("alpha", emote);
        };
        // A remaining video doesn't keep them
        const int chat = app->open("alpha");
        const int video = manager()->openTab(ViewKey::video(channel("alpha")), "alpha");
        load();
        QVERIFY(isLoaded());
        manager()->closeTab(chat);
        QVERIFY(!isLoaded());

        // The video was left of a tab with both
        manager()->addPaneToTab(video, ViewKey::chat(channel("alpha")), "alpha", manager()->tab(video)->splitTree.rootId(),
                                SplitDirection::Horizontal, false);
        load();
        manager()->removePaneFromTab(video, manager()->tab(video)->splitTree.allLeaves().last());
        manager()->closeTab(video);
        QVERIFY(!isLoaded());
    }
    void panesFollowAResolvedChannelId()
    {
        const int id = app->open("alpha");
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(ViewKey::chat(channel("alpha")), "alpha");
        auto* connection = ChatConnectionManager::instance()->getConnection(channel("alpha"));
        QVERIFY(connection && connection->provider);
        emit connection->provider->channelIdResolved("42");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        const auto resolved = ViewKey::chat(channel("42"));
        auto* otherPanes = window->tabChatWidget()->splitContainer();
        QCOMPARE(connections(), QList<ConnectionKey>{resolved.channel});
        QCOMPARE(SplitTree::fromJson(savedTree(id)).views(), QList<ViewKey>{resolved});
        for (auto* panes : {container(), otherPanes}) {
            QCOMPARE(panes->splitTree().views(), QList<ViewKey>{resolved});
            QCOMPARE(panes->findChild<SplitPane*>()->view(), resolved);
        }
        // Nothing stays subscribed under the old key
        manager()->closeTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(connections(), QList<ConnectionKey>{resolved.channel});
        emit window->tabChatWidget()->tabCloseRequested(window->tabChatWidget()->currentTabId());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(connections().isEmpty());
    }
    void aChatWindowKeepsItsOwnTabDroppedOnIt()
    {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(ViewKey::chat(channel("alpha")), "alpha");
        auto* bar = window->tabChatWidget()->tabBar();
        const int local = bar->tabIds().first();
        QMimeData mime;
        ViewDrag::writeTab(&mime, local, bar->viewForTab(local), bar->channelForTab(local));
        QVERIFY(!dropOn(window, mime));
        QCOMPARE(bar->tabIds(), QList<int>{local});
    }
    void onlyChatsConnect()
    {
        const int id = manager()->openTab(ViewKey::video(channel("alpha")), "alpha");
        QVERIFY(connections().isEmpty());
        manager()->addPaneToTab(id, ViewKey::chat(channel("alpha")), "alpha", manager()->tab(id)->splitTree.rootId(),
                                SplitDirection::Horizontal, false);
        QCOMPARE(connections(), QList<ConnectionKey>{channel("alpha")});
        manager()->removePaneFromTab(id, manager()->tab(id)->splitTree.allLeaves().last());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(connections().isEmpty());
    }
    void rebuildingThePanesKeepsTheirConnections()
    {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(ViewKey::chat(channel("alpha")), "alpha");
        auto* panes = window->tabChatWidget()->splitContainer();
        const auto root = panes->splitTree().rootId();
        QMimeData mime;
        for (const QString name : {"bravo", "charlie"}) {
            ViewDrag::write(&mime, {ViewKey::chat(channel(name)), name});
            emit panes->findChild<SplitPane*>()->splitRequested(root, SplitDirection::Horizontal, *ViewDrag::read(&mime), false);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        QTRY_COMPARE(connections().size(), 3);
    }
    void editingAViewSavesItWithoutBuildingItAgain()
    {
        const int id = manager()->openView(notes("plans"));
        auto* view = shownNotes();
        QVERIFY(view);
        view->edit("holidays");
        QCOMPARE(shownNotes(), view);
        QCOMPARE(app->tabs()->tabBar()->tabName(id), QString("Notes: holidays"));
        const auto saved = savedTree(id);
        QCOMPARE(saved["version"].toInt(), 2);
        QCOMPARE(SplitTree::fromJson(saved).mainView(), notes("holidays"));
        QCOMPARE(manager()->openView(notes("holidays")), id);
    }
    void sessionsOutliveTabSwitchesButNotTheirTab()
    {
        std::weak_ptr<NotesSession> session;
        const int id = manager()->openView(notes("plans"));
        {
            auto own = notesSession(notes("plans"));
            own->draft = "pack";
            session = own;
        }
        app->open("alpha");
        QVERIFY(!shownNotes());
        manager()->openView(notes("plans"));
        QVERIFY(shownNotes());
        QVERIFY(!session.expired());
        QCOMPARE(notesSession(notes("plans"))->draft, QString("pack"));
        manager()->closeTab(id);
        QVERIFY(session.expired());
    }
    void tabsOnlyOfferWhatTheirViewsCanDo()
    {
        const int plain = manager()->openView(notes("plans"));
        const int chat = app->open("alpha");
        QCOMPARE(menuOf(plain), (QStringList{"Rename Tab", "", "Close Tab"}));
        QCOMPARE(menuOf(chat), (QStringList{"Rename Tab", "Hide Tab", "Reconnect", "", "Close Tab"}));
        // Closing hides a tab by default, but nothing could show this one again
        emit app->tabs()->tabCloseRequested(plain);
        QVERIFY(!manager()->tab(plain));
        emit app->tabs()->tabCloseRequested(chat);
        QVERIFY(manager()->tab(chat) && manager()->tab(chat)->isHidden);
    }
    void aViewCanCloseItself()
    {
        manager()->openView(notes("plans"));
        shownNotes()->finish();
        QVERIFY(!shownNotes());
        QCOMPARE(manager()->tabCount(), 0);
    }
    void draggedViewsStayWhatTheyAre_data()
    {
        QTest::addColumn<bool>("isVideo");
        QTest::newRow("notes") << false;
        QTest::newRow("video") << true;
    }
    void draggedViewsStayWhatTheyAre()
    {
        QFETCH(bool, isVideo);
        const ViewKey view = isVideo ? ViewKey::video(channel("bravo")) : notes("plans");
        const int id = app->open("alpha");
        manager()->addPaneToTab(id, view, "bravo", manager()->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // From its pane to the tab bar
        QMimeData pane;
        ViewDrag::write(&pane, {view, "bravo", container()->splitTree().allLeaves().last()});
        QVERIFY(dropOn(app->tabs()->tabBar(), pane));
        QCOMPARE(manager()->tab(id)->splitTree.views(), QList<ViewKey>{ViewKey::chat(channel("alpha"))});
        const int own = manager()->activeTabId();
        QCOMPARE(manager()->tab(own)->splitTree.views(), QList<ViewKey>{view});

        // The tab to another window, and back
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        auto* bar = app->tabs()->tabBar();
        QMimeData tab;
        ViewDrag::writeTab(&tab, own, bar->viewForTab(own), bar->channelForTab(own));
        QVERIFY(dropOn(window->tabChatWidget()->tabBar(), tab));
        QVERIFY(!manager()->tab(own));
        auto* panes = window->tabChatWidget()->splitContainer();
        QCOMPARE(panes->splitTree().views(), QList<ViewKey>{view});

        auto* otherBar = window->tabChatWidget()->tabBar();
        const int local = otherBar->tabIds().first();
        QMimeData back;
        ViewDrag::writeTab(&back, local, otherBar->viewForTab(local), otherBar->channelForTab(local));
        QVERIFY(dropOn(bar, back));
        QCOMPARE(manager()->activeTab()->splitTree.views(), QList<ViewKey>{view});
        QCOMPARE(connections(), QList<ConnectionKey>{channel("alpha")});
    }
    void shortDragDataOfOlderVersionsIsStillRead()
    {
        QByteArray data;
        QDataStream stream(&data, QIODevice::WriteOnly);
        stream << static_cast<int>(PlatformType::Kick) << QString("668") << 7 << QString("Alpha");
        QMimeData mime;
        mime.setData("application/x-streamchat-pane", data);
        auto dragged = ViewDrag::read(&mime);
        QVERIFY(dragged);
        QCOMPARE(dragged->view, ViewKey::chat({PlatformType::Kick, "668", 7}));
        QCOMPARE(dragged->channelName, QString("Alpha"));

        const auto node = QUuid::createUuid();
        stream << node << 1;
        mime.setData("application/x-streamchat-pane", data);
        dragged = ViewDrag::read(&mime);
        QVERIFY(dragged && dragged->view.isVideo());
        QCOMPARE(dragged->nodeId, node);

        mime.setData("application/x-streamchat-pane", QByteArray(3, '\0'));
        QVERIFY(!ViewDrag::read(&mime));
    }
    void unknownViewsSaySoAndAreKept()
    {
        const ViewKey future{"future", channel("alpha"), "42"};
        const int id = manager()->openTab(future, "alpha");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(container()->findChild<QLabel*>("paneUnavailable"));
        QVERIFY(connections().isEmpty());
        QCOMPARE(SplitTree::fromJson(savedTree(id)).views(), QList<ViewKey>{future});
    }
    void chatWindowsRestoreTheirViews()
    {
        const QString windowId = "view-types";
        {
            ChatWindow window(windowId);
            window.openView(ViewKey::chat(channel("alpha")), "alpha");
            window.openView(ViewKey::video(channel("bravo")), "bravo");
            window.openView(notes("plans"), {});
            window.saveState();
        }
        QCOMPARE(QSettings().value("chatWindows/" + windowId + "/tabKeys").toStringList(),
                 (QStringList{"0:alpha:0", "0:bravo:0", ""}));  // Read by older versions

        ChatWindow window(windowId);
        window.restoreState();
        auto* bar = window.tabChatWidget()->tabBar();
        QCOMPARE(bar->count(), 3);
        QStringList names;
        QList<ViewKey> views;
        for (int id : bar->tabIds()) {
            names.append(bar->tabName(id));
            views.append(bar->viewForTab(id));
        }
        QCOMPARE(names, (QStringList{"alpha", "bravo", "Notes: plans"}));
        QCOMPARE(views, (QList<ViewKey>{ViewKey::chat(channel("alpha")), ViewKey::video(channel("bravo")), notes("plans")}));
        QCOMPARE(connections(), QList<ConnectionKey>{channel("alpha")});
    }
    void aChatWindowWithASingleViewRestoresIt()
    {
        {
            ChatWindow window("single-view");
            window.openView(notes("plans"), {});
            window.saveState();
        }
        ChatWindow window("single-view");
        window.restoreState();
        QCOMPARE(window.tabChatWidget()->tabBar()->count(), 1);
    }
};
QTEST_MAIN(TestViewTypes)
#include "test_view_types.moc"
