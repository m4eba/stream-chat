#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "ui/split/split_pane.h"
#include <QDropEvent>
#include <QMimeData>
#include <QTextEdit>
#include <QWindow>

Q_DECLARE_METATYPE(DropZone)

class TestSplitPaneAdvanced : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    int openSplit() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, {PlatformType::Twitch, "bravo", 0}, "bravo",
                              manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(50);
        return id;
    }
    SplitContainer* container() { return app->tabs()->splitContainer(); }
    static void fillDragData(QMimeData& mime, const QString& name, const QUuid& sourceNode = {}) {
        QByteArray data;
        QDataStream stream(&data, QIODevice::WriteOnly);
        stream << static_cast<int>(PlatformType::Twitch) << name << 0 << name << sourceNode
               << static_cast<int>(PaneContentType::Chat);
        mime.setData("application/x-streamchat-pane", data);
        mime.setText(name);
    }
    // Drops a channel of the sidebar, or the pane sourceNode, at a point of the split view
    bool dropAt(const QPoint& pos, const QString& name, const QUuid& sourceNode = {}) {
        QMimeData mime;
        fillDragData(mime, name, sourceNode);
        QWidget* target = container()->childAt(pos);
        while (target && !target->acceptDrops()) target = target->parentWidget();
        if (!target) return false;
        const QPoint local = target->mapFrom(container(), pos);
        QDragEnterEvent enter(local, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &enter);
        highlight = QRect();
        auto* marker = container()->findChild<QWidget*>("edgeDropHighlight");
        if (marker && marker->isVisible()) highlight = marker->geometry();
        QDropEvent drop(local, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &drop);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return enter.isAccepted() && drop.isAccepted();
    }
    QRect highlight;
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void nestedSplitsBuildTheRealPaneHierarchy() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        const auto first = manager->tab(id)->splitTree.rootId();
        manager->addPaneToTab(id, {PlatformType::Twitch, "bravo", 0}, "bravo", first, SplitDirection::Horizontal, false);
        manager->addPaneToTab(id, {PlatformType::Twitch, "charlie", 0}, "charlie", first, SplitDirection::Vertical, false);
        manager->setActiveTab(id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 3);
        manager->removePaneFromTab(id, first);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(app->tabs()->splitContainer()->findChildren<SplitPane*>().size(), 2);
        QCOMPARE(manager->tab(id)->splitTree.allLeaves().size(), 2);
    }
    void selectingTheShownTabKeepsItsPanes() {
        const int first = openSplit();
        app->open("charlie");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        app->tabs()->setCurrentTab(first);
        // Includes panes that were built and thrown away at once
        QCOMPARE(container()->findChildren<SplitPane*>().size(), 1 + 2);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto panes = container()->findChildren<SplitPane*>();
        QCOMPARE(panes.size(), 2);
        app->tabs()->setCurrentTab(first);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(container()->findChildren<SplitPane*>(), panes);
    }
    void replacingAConnectionRebuildsTheDisplayedPane() {
        const int id = app->open("alpha");
        auto* manager = ChatTabManager::instance();
        manager->replacePaneInTab(id, manager->tab(id)->splitTree.rootId(),
                                  {PlatformType::Twitch, "bravo", 0}, "bravo");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto panes = app->tabs()->splitContainer()->findChildren<SplitPane*>();
        QCOMPARE(panes.size(), 1);
        QCOMPARE(panes.first()->connectionKey().channelId, QString("bravo"));
        QCOMPARE(app->tabs()->tabBar()->connectionKeyForTab(id).channelId, QString("bravo"));
    }
    void droppingOnTheOuterEdgeUsesTheWholeWidthOrHeight_data() {
        QTest::addColumn<DropZone>("zone");
        QTest::addColumn<bool>("movesPane");
        QTest::newRow("top") << DropZone::Top << false;
        QTest::newRow("bottom") << DropZone::Bottom << false;
        QTest::newRow("left") << DropZone::Left << false;
        QTest::newRow("right") << DropZone::Right << false;
        QTest::newRow("own pane to the bottom") << DropZone::Bottom << true;
    }
    void droppingOnTheOuterEdgeUsesTheWholeWidthOrHeight() {
        QFETCH(DropZone, zone);
        QFETCH(bool, movesPane);
        openSplit();
        const QRect area = container()->rect();
        QPoint pos(area.width() / 4, area.height() / 3);
        if (zone == DropZone::Top) pos.setY(4);
        if (zone == DropZone::Bottom) pos.setY(area.height() - 5);
        if (zone == DropZone::Left) pos.setX(4);
        if (zone == DropZone::Right) pos.setX(area.width() - 5);
        const QUuid own = movesPane ? container()->splitTree().allLeaves().first() : QUuid();
        QVERIFY(dropAt(pos, movesPane ? "alpha" : "charlie", own));

        const bool horizontal = zone == DropZone::Left || zone == DropZone::Right;
        QVERIFY(qAbs(highlight.height() - (horizontal ? area.height() : area.height() / 2)) <= 1);
        QVERIFY(qAbs(highlight.width() - (horizontal ? area.width() / 2 : area.width())) <= 1);
        QVERIFY(!container()->findChild<QWidget*>("edgeDropHighlight")->isVisible());

        const auto& tree = container()->splitTree();
        const auto* root = tree.node(tree.rootId());
        QCOMPARE(root->direction, horizontal ? SplitDirection::Horizontal : SplitDirection::Vertical);
        const bool first = zone == DropZone::Top || zone == DropZone::Left;
        const auto* dropped = tree.node(first ? root->childA : root->childB);
        QVERIFY(dropped->isLeaf());
        QCOMPARE(dropped->connectionKey.channelId, QString(movesPane ? "alpha" : "charlie"));
        QCOMPARE(tree.allLeaves().size(), movesPane ? 2 : 3);
    }
    // Sends the events to the window, so Qt picks the target widgets like in a real drag
    void theHighlightGoesAwayWhenTheDragLeavesTheWindow() {
        openSplit();
        QMimeData mime;
        fillDragData(mime, "charlie");
        QWidget* topLevel = container()->window();
        QWindow* window = topLevel->windowHandle();
        const int inside = container()->width() * 3 / 4;
        const int edge = container()->width() - 5;
        auto inWindow = [&](int x) {
            return container()->mapTo(topLevel, QPoint(x, container()->height() / 2));
        };
        auto moveTo = [&](int x) {
            QDragMoveEvent move(inWindow(x), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &move);
        };
        QDragEnterEvent enter(inWindow(inside), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &enter);
        moveTo(edge);
        auto* marker = container()->findChild<QWidget*>("edgeDropHighlight");
        QVERIFY(marker && marker->isVisible());
        moveTo(inside);
        QVERIFY(!marker->isVisible());

        moveTo(edge);
        QVERIFY(marker->isVisible());
        QDragLeaveEvent leave;
        QCoreApplication::sendEvent(window, &leave);
        QVERIFY(!marker->isVisible());

        QCoreApplication::sendEvent(window, &enter);
        moveTo(edge);
        QDropEvent drop(inWindow(edge), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &drop);
        QVERIFY(!marker->isVisible());
        QCOMPARE(container()->splitTree().allLeaves().size(), 3);
    }
    void droppingInsideAPaneStillSplitsOnlyThatPane() {
        openSplit();
        auto* pane = container()->findChildren<SplitPane*>().first();
        const QPoint pos = pane->mapTo(container(), QPoint(pane->width() / 2, 90));
        QVERIFY(dropAt(pos, "charlie"));
        QVERIFY(highlight.isNull());
        const auto& tree = container()->splitTree();
        QCOMPARE(tree.node(tree.rootId())->direction, SplitDirection::Horizontal);
        QCOMPARE(tree.allLeaves().size(), 3);
    }
    void theMessageFieldDoesNotSwallowDraggedPanes() {
        app->open("alpha", app->addAccount("viewer"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(50);
        auto* input = container()->findChild<QTextEdit*>();
        QVERIFY(input);
        QPointer<QTextEdit> guard(input);
        QVERIFY(dropAt(input->mapTo(container(), input->rect().center()), "bravo"));
        QVERIFY(!guard || guard->toPlainText().isEmpty());
        QCOMPARE(container()->splitTree().allLeaves().size(), 2);
    }
    void theHeaderFollowsTheSettings() {
        auto* settings = SettingsManager::instance();
        const int id = app->open("alpha", app->addAccount("viewer"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "alpha"}, true, 1234);
        auto header = [this] { return container()->findChildren<SplitPaneHeader*>().first(); };
        auto shown = [&](const QString& name) { return header()->findChild<QWidget*>(name)->isVisible(); };

        QVERIFY(shown("paneLiveDot") && shown("paneViewers"));
        settings->setShowPaneLiveDot(false);
        QVERIFY(!shown("paneLiveDot") && shown("paneViewers"));
        settings->setShowPaneViewers(false);
        QVERIFY(!shown("paneViewers"));
        settings->setShowPaneLiveDot(true);
        settings->setShowPaneViewers(true);

        QVERIFY(!header()->findChild<AccountIcon*>()->isVisible());
        settings->setPaneAccountIcon(PaneAccountIcon::Always);
        QVERIFY(header()->findChild<AccountIcon*>()->isVisible());
        settings->setPaneAccountIcon(PaneAccountIcon::CombinedTabs);
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(id, {PlatformType::Twitch, "bravo", 0}, "bravo",
                              manager->tab(id)->splitTree.rootId(), SplitDirection::Horizontal, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(container()->findChildren<AccountIcon*>().size(), 2);
        for (auto* icon : container()->findChildren<AccountIcon*>()) QVERIFY(icon->isVisible());
        settings->setPaneAccountIcon(PaneAccountIcon::Never);
        for (auto* icon : container()->findChildren<AccountIcon*>()) QVERIFY(!icon->isVisible());
        settings->setPaneAccountIcon(PaneAccountIcon::CombinedTabs);
    }
};
QTEST_MAIN(TestSplitPaneAdvanced)
#include "test_split_pane_advanced.moc"
