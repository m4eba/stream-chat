#include <QtTest>
#include <QLineEdit>
#include <QShortcut>
#include <QSlider>
#include "helpers/desktop_test_harness.h"
#include "core/models/message_query.h"
#include "services/window_manager.h"
#include "ui/channel_sidebar.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/find_bar.h"
#include "ui/chat_window.h"
#include "ui/full_screen.h"
#include "ui/split/split_pane.h"
#ifdef HAVE_MULTIMEDIA
#include "ui/player/player_cell_widget.h"
#include "ui/player/stream_player_window.h"
#endif

class TestFullScreen : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static ConnectionKey channel(const QString& name) { return {PlatformType::Twitch, name, 0}; }
    static SplitTree split(const ViewKey& left, const ViewKey& right, SplitDirection direction, double ratio)
    {
        SplitTree tree;
        const QUuid first = tree.createLeaf(left);
        tree.setRootId(tree.createBranch(direction, first, tree.createLeaf(right), ratio));
        return tree;
    }
    QList<SplitPane*> showPanes(const ViewKey& left, const ViewKey& right,
                                SplitDirection direction = SplitDirection::Horizontal, double ratio = 0.5)
    {
        auto* container = app->tabs()->splitContainer();
        const int id = ChatTabManager::instance()->openTab(left, "alpha");
        ChatTabManager::instance()->setSplitTree(id, split(left, right, direction, ratio));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto panes = container->findChildren<SplitPane*>();
        std::sort(panes.begin(), panes.end(), [&](auto* a, auto* b) { return a->view() == left && b->view() != left; });
        return panes;
    }
    static QWidget* header(SplitPane* pane) { return pane->findChild<SplitPaneHeader*>(); }
    static bool isCursorHidden()
    {
        const QCursor* cursor = QApplication::overrideCursor();
        return cursor && cursor->shape() == Qt::BlankCursor;
    }
    static void pressF11(QWidget* window)
    {
        QApplication::setActiveWindow(window);  // Nothing else does without a window manager
        QTest::keyClick(window, Qt::Key_F11);
    }
    static void moveMouse(QWidget* widget, const QPoint& pos)
    {
        QTest::mouseMove(widget, pos - QPoint(5, 5));
        QTest::qWait(20);
        QTest::mouseMove(widget, pos);
    }

private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup()
    {
        FullScreen::leave(app->window());
        app->clear();
    }

    void onlyThePanesRemain()
    {
        const auto panes = showPanes(ViewKey::chat(channel("alpha")), ViewKey::chat(channel("beta")));
        QCOMPARE(panes.size(), 2);
        auto* window = app->window();
        auto* sidebar = window->findChild<ChannelSidebar*>();
        const int sidebarWidth = sidebar->width();
        const QRect normal = window->geometry();

        pressF11(window);
        QTRY_VERIFY(window->isFullScreen());
        QVERIFY(!sidebar->isVisible() && !app->tabs()->tabBar()->isVisible());
        for (auto* pane : panes) {
            QVERIFY(!header(pane)->isVisible());
            QTRY_COMPARE(pane->widget()->geometry(), pane->rect());
        }

        // Escape goes through the focused widget
        QTest::keyClick(panes[0]->widget(), Qt::Key_Escape);
        QTRY_VERIFY(!window->isFullScreen());
        QVERIFY(sidebar->isVisible() && app->tabs()->tabBar()->isVisible());
        QTRY_COMPARE(window->size(), normal.size());
        QTRY_COMPARE(sidebar->width(), sidebarWidth);
        for (auto* pane : panes) {
            QVERIFY(header(pane)->isVisible());
            QTRY_COMPARE(pane->widget()->y(), header(pane)->height());
        }
    }
    void theHeaderFollowsTheMouse()
    {
        const auto panes = showPanes(ViewKey::chat(channel("alpha")), ViewKey::chat(channel("beta")));
        pressF11(app->window());
        QTRY_COMPARE(panes[0]->widget()->geometry(), panes[0]->rect());

        moveMouse(panes[0]->widget(), panes[0]->rect().center());
        QTRY_VERIFY(header(panes[0])->isVisible());
        QVERIFY(!header(panes[1])->isVisible());
        QCOMPARE(header(panes[0])->width(), panes[0]->width());
        QCOMPARE(panes[0]->widget()->geometry(), panes[0]->rect());  // Nothing moves

        moveMouse(panes[1]->widget(), panes[1]->rect().center());
        QTRY_VERIFY(header(panes[1])->isVisible());
        QVERIFY(!header(panes[0])->isVisible());
        QTRY_VERIFY(!header(panes[1])->isVisible());
        // Over the chat too, which has a cursor of its own
        QVERIFY(isCursorHidden());
        moveMouse(panes[0]->widget(), panes[0]->rect().center());
        QTRY_VERIFY(!isCursorHidden());

        // It stays below a mouse that is about to click
        moveMouse(panes[1]->widget(), {50, 10});
        QTRY_VERIFY(header(panes[1])->isVisible());
        QTest::qWait(2500);
        QVERIFY(header(panes[1])->isVisible());
    }
    void controlsAtTheTopAreNotCovered()
    {
        const auto panes = showPanes(MessageQuery("hello").view(), ViewKey::chat(channel("alpha")));
        pressF11(app->window());
        QTRY_COMPARE(panes[1]->widget()->geometry(), panes[1]->rect());
        auto* search = panes[0]->findChild<QWidget*>("searchBar");
        QVERIFY(header(panes[0])->isVisible());
        QVERIFY(search->mapTo(panes[0], QPoint()).y() >= header(panes[0])->height());

        auto* chat = panes[1]->findChild<ChatPaintView*>();
        chat->setFocus();
        FindBar::open(app->window());
        auto* find = chat->findChild<FindBar*>();
        QVERIFY(find && find->isVisible());
        moveMouse(panes[1]->widget(), panes[1]->rect().center());
        QTRY_VERIFY(header(panes[1])->isVisible());
        QVERIFY(find->mapTo(panes[1], QPoint()).y() >= header(panes[1])->height());

        // Escape closes only the find bar at first
        QTest::keyClick(find->findChild<QLineEdit*>(), Qt::Key_Escape);
        QVERIFY(!find->isVisible() && app->window()->isFullScreen());
        FindBar::open(app->window());
        FullScreen::leave(app->window());
        QTRY_VERIFY(!app->window()->isFullScreen());
        QTRY_VERIFY(find->y() < header(panes[1])->height());
    }
    void panesBuiltLaterHaveNoHeaderEither()
    {
        showPanes(ViewKey::chat(channel("alpha")), ViewKey::chat(channel("beta")));
        pressF11(app->window());
        QTRY_VERIFY(app->window()->isFullScreen());
        for (auto* pane : showPanes(ViewKey::chat(channel("gamma")), ViewKey::chat(channel("delta"))))
            QVERIFY(!header(pane)->isVisible());
    }
    void chatWindowsHaveItToo()
    {
        auto* window = WindowManager::instance()->createWindow();
        window->show();
        window->openView(ViewKey::chat(channel("alpha")), "alpha");
        QVERIFY(QTest::qWaitForWindowExposed(window));
        pressF11(window);
        QTRY_VERIFY(window->isFullScreen());
        QVERIFY(!window->tabChatWidget()->tabBar()->isVisible());
        QVERIFY(!app->window()->isFullScreen());
        QVERIFY(app->tabs()->tabBar()->isVisible());
        window->close();
    }
    void holdingTheKeySwitchesOnce()
    {
        const auto shortcuts = app->window()->findChildren<QShortcut*>();
        const auto f11 = std::find_if(shortcuts.begin(), shortcuts.end(),
                                      [](auto* shortcut) { return shortcut->key() == QKeySequence(Qt::Key_F11); });
        QVERIFY(f11 != shortcuts.end());
        QVERIFY(!(*f11)->autoRepeat());
    }
    void aWindowComesBackInItsNormalSize()
    {
        ChatWindow window("saved");
        window.resize(700, 500);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        FullScreen::toggle(&window);
        QVERIFY(window.isFullScreen());
        window.saveState();
        ChatWindow restored("saved");
        QVERIFY(!restored.isFullScreen());
        QCOMPARE(restored.size(), QSize(700, 500));
    }
#ifdef HAVE_MULTIMEDIA
    void aPlayerCanLeaveATabInFullScreen()
    {
        const auto panes = showPanes(ViewKey::video(channel("alpha")), ViewKey::chat(channel("alpha")));
        QPointer<PlayerCellWidget> cell(panes[0]->findChild<PlayerCellWidget*>());
        QPointer<SplitPane> chat(panes[1]);
        cell->setMuted(true);
        pressF11(app->window());
        QTRY_COMPARE(panes[0]->widget()->geometry(), panes[0]->rect());
        moveMouse(cell, cell->rect().center());
        QTRY_VERIFY(header(panes[0])->isVisible());
        header(panes[0])->findChild<QPushButton*>("panePopOut")->click();

        const auto windows = StreamPlayerManager::instance()->windows();
        QCOMPARE(windows.size(), 1);
        QVERIFY(cell);
        QCOMPARE(cell->window(), windows.first());
        // There is no header above its controls anymore
        cell->showControls();
        auto* topBar = cell->findChild<QWidget*>("topBar");
        QTRY_VERIFY(topBar->isVisible());
        QTRY_COMPARE(topBar->mapTo(cell.data(), QPoint()).y(), 0);
        QVERIFY(cell->findChild<QWidget*>("persistentMuteIndicator")->geometry().bottom() < topBar->height());

        // The tab goes on in full screen
        QVERIFY(app->window()->isFullScreen());
        QVERIFY(chat && !header(chat)->isVisible());
        QTRY_COMPARE(chat->widget()->geometry(), chat->rect());
        windows.first()->close();
    }
    void theControlsOfAPlayerComeWithTheHeader()
    {
        const auto panes = showPanes(ViewKey::video(channel("alpha")), ViewKey::chat(channel("alpha")));
        auto* cell = panes[0]->findChild<PlayerCellWidget*>();
        auto* button = cell->findChild<QPushButton*>("fullScreenButton");
        auto* topBar = cell->findChild<QWidget*>("topBar");
        cell->showControls();
        QVERIFY(button->isVisible());
        button->click();
        QTRY_VERIFY(app->window()->isFullScreen());
        QTRY_COMPARE(panes[0]->widget()->geometry(), panes[0]->rect());

        moveMouse(cell, cell->rect().center());
        QTRY_VERIFY(header(panes[0])->isVisible());
        QVERIFY(topBar->isVisible());
        QTRY_COMPARE(topBar->mapTo(panes[0], QPoint()).y(), header(panes[0])->height());
        QTRY_VERIFY(!header(panes[0])->isVisible());
        QVERIFY(!topBar->isVisible());

        // They can show without the header, if the window changes below the mouse
        cell->showControls();
        QVERIFY(topBar->isVisible() && !header(panes[0])->isVisible());
        app->tabs()->splitContainer()->hideControls();
        QVERIFY(!topBar->isVisible());

        // They stay below a mouse that is about to click
        moveMouse(button, button->rect().center());
        QTRY_VERIFY(button->isVisible());
        QTest::qWait(2500);
        QVERIFY(button->isVisible());

        QTest::mouseDClick(cell, Qt::LeftButton, {}, cell->rect().center());
        QTRY_VERIFY(!app->window()->isFullScreen());
        cell->showControls();
        QTRY_COMPARE(topBar->mapTo(cell, QPoint()).y(), 0);
    }
    void theControlsDontStayWhenTheMouseWasOnTheHeader()
    {
        // Far down, so that the header stays below the mouse when the tabs come back
        const auto panes = showPanes(ViewKey::chat(channel("alpha")), ViewKey::video(channel("alpha")),
                                     SplitDirection::Vertical, 0.75);
        auto* cell = panes[1]->findChild<PlayerCellWidget*>();
        pressF11(app->window());
        QTRY_COMPARE(panes[1]->widget()->geometry(), panes[1]->rect());
        moveMouse(cell, cell->rect().center());
        QTRY_VERIFY(header(panes[1])->isVisible());
        moveMouse(header(panes[1]), header(panes[1])->rect().center());
        QVERIFY(cell->areControlsVisible());

        FullScreen::leave(app->window());
        QTRY_VERIFY(!app->window()->isFullScreen());
        QTRY_VERIFY(header(panes[1])->underMouse());
        QTRY_VERIFY(!cell->areControlsVisible());
    }
    void theControlsFitIntoSmallPlayers()
    {
        auto* window = new StreamPlayerWindow;
        window->addStream({Channel("alpha", "alpha", "alpha", PlatformType::Twitch), "1"}, PlatformType::Twitch);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* cell = window->cellAt(0, 0);
        auto* bar = cell->findChild<QWidget*>("bottomBar");
        auto* slider = bar->findChild<QSlider*>();
        auto* mute = bar->findChild<QPushButton*>("volumeMuteButton");
        auto* captions = bar->findChild<QPushButton*>("captionButton");
        auto* chat = bar->findChild<QPushButton*>("vodChatButton");
        const auto areaOf = [bar](QWidget* widget) { return QRect(widget->mapTo(bar, QPoint()), widget->size()); };
        const auto fits = [&] {
            QRect previous;
            for (const char* name : {"playPauseButton", "volumeMuteButton", "", "vodChatButton", "captionButton", "playerSettings",
                                     "fullScreenButton"}) {
                QWidget* control = *name ? bar->findChild<QWidget*>(name) : slider;
                if (!control->isVisible()) continue;
                const QRect area = areaOf(control);
                if (area.left() <= previous.right() || !bar->rect().contains(area)) return false;
                previous = area;
            }
            // The speaker stays next to the play button
            return areaOf(mute).left() - areaOf(bar->findChild<QWidget*>("playPauseButton")).right() < 12;
        };
        for (const int width : {640, 420, 330, 280, 260, 172}) {
            moveMouse(cell, {20, 20});
            window->resize(width, 180);
            QTRY_COMPARE(window->width(), width);
            cell->showControls();
            QTRY_VERIFY(fits());
            QCOMPARE(slider->isVisible(), width > 410);
            QCOMPARE(captions->isVisible(), width > 230);
            QCOMPARE(chat->isVisible(), width > 270);
            for (const char* name : {"playerSettings", "fullScreenButton"})
                QVERIFY(bar->findChild<QWidget*>(name)->isVisible());

            moveMouse(mute, mute->rect().center());
            QTRY_VERIFY(slider->isVisible());
            QTRY_VERIFY(fits());
            QTRY_VERIFY(slider->width() >= 40);
        }
        window->close();
    }
    void playerWindowsHaveItToo()
    {
        for (const QString& vodId : {QString(), QString("1")}) {
            QPointer<StreamPlayerWindow> window = new StreamPlayerWindow;
            window->addStream({Channel("alpha", "alpha", "alpha", PlatformType::Twitch), vodId}, PlatformType::Twitch);
            window->show();
            QVERIFY(QTest::qWaitForWindowExposed(window));
            auto* cell = window->cellAt(0, 0);
            const QRect normal = window->geometry();
            cell->showControls();
            auto* button = cell->findChild<QPushButton*>("fullScreenButton");
            QVERIFY(button->isVisible());
            QVERIFY(cell->rect().contains(QRect(button->mapTo(cell, QPoint()), button->size())));
            button->click();
            QTRY_VERIFY(window->isFullScreen());
            QTRY_COMPARE(QRect(cell->mapTo(window, QPoint()), cell->size()), window->rect());

            // Dragging the video moves the window otherwise
            const QRect full = window->geometry();
            QTest::mousePress(cell, Qt::LeftButton, {}, cell->rect().center());
            QTest::mouseMove(cell, cell->rect().center() + QPoint(60, 40));
            QTest::mouseRelease(cell, Qt::LeftButton, {}, cell->rect().center() + QPoint(60, 40));
            QCOMPARE(window->geometry(), full);

            moveMouse(cell, cell->rect().center());
            QTRY_VERIFY(cell->areControlsVisible());
            QTRY_VERIFY(!cell->areControlsVisible());
            QVERIFY(isCursorHidden());
            moveMouse(button, button->rect().center());
            QTRY_VERIFY(cell->areControlsVisible());
            QTest::qWait(2500);
            QVERIFY(cell->areControlsVisible() && !isCursorHidden());
            moveMouse(cell, cell->rect().center());
            QTRY_VERIFY(isCursorHidden());

            QTest::keyClick(cell, Qt::Key_Escape);
            QTRY_VERIFY(!window->isFullScreen());
            QTRY_COMPARE(window->geometry(), normal);
            QVERIFY(!isCursorHidden());
            QVERIFY(cell->areControlsVisible());  // The mouse is still over it

            QTest::mouseDClick(cell, Qt::LeftButton, {}, cell->rect().center());
            QTRY_VERIFY(window->isFullScreen());
            pressF11(window);
            QTRY_VERIFY(!window->isFullScreen());
            window->close();
            QTRY_VERIFY(!window);
        }
    }
#endif
};

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    TestFullScreen test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_full_screen.moc"
