#include "main_window.h"
#include "chat_window.h"
#include "full_screen.h"
#include "player/player_cell_widget.h"
#include "player/stream_player_window.h"
#include "services/chat_tab_manager.h"
#include "services/window_manager.h"
#include "vod/vod_session.h"
#include "vod/vod_views.h"

// Null if a tab of the main window has the chat, or if it isn't open
static ChatWindow* otherWindowWith(const ViewKey& chat)
{
    if (!ChatTabManager::instance()->findVisibleTabs(chat).isEmpty()) return nullptr;
    for (auto* window : WindowManager::instance()->windows())
        if (window->hasView(chat)) return window;
    return nullptr;
}

static SplitContainer* panesAround(QWidget* widget)
{
    while (widget && !qobject_cast<SplitContainer*>(widget)) widget = widget->parentWidget();
    return static_cast<SplitContainer*>(widget);
}

static void bringToFront(QWidget* window)
{
    window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
    window->raise();
    window->activateWindow();
}

// Switching to another tab would stop a player in a pane, so the chat comes to it instead. False if the
// player is in a window of its own, or if another window has the chat
static bool showBesidePlayer(PlayerCellWidget* player, const ViewKey& chat)
{
    auto* panes = panesAround(player);
    if (!panes) return false;
    if (panes->splitTree().views().contains(chat)) return true;

    auto* manager = ChatTabManager::instance();
    ChatWindow* other = otherWindowWith(chat);
    const int tab = manager->findVisibleTabs(chat).value(0, -1);
    const bool isInMainWindow = qobject_cast<MainWindow*>(player->window());
    if (other ? other != player->window() : tab >= 0 && !isInMainWindow) return false;

    panes->openBeside(player, chat, player->channel().name());
    if (other) other->removeFromOtherTab(chat);
    else if (tab >= 0) manager->removePaneFromTab(tab, manager->tab(tab)->splitTree.leafWith(chat));
    return true;
}

void MainWindow::connectVodChats()
{
    auto* players = StreamPlayerManager::instance();
    connect(players, &StreamPlayerManager::vodOpened, this, [](const Vod& vod) {
        const ViewKey chat = VodViews::chat(vod.platform, vod.channelId, vod.id);
        auto* player = qobject_cast<PlayerCellWidget*>(VodSession::get(vod.platform, vod.id)->player());
        if (showBesidePlayer(player, chat) || otherWindowWith(chat)) return;
        ChatTabManager::instance()->openView(chat, vod.channelName);
    });
    connect(players, &StreamPlayerManager::vodChatRequested, this, &MainWindow::showVodChat);
}

void MainWindow::showVodChat(PlayerCellWidget* player, const ViewKey& chat)
{
    if (showBesidePlayer(player, chat)) return;

    ChatWindow* other = otherWindowWith(chat);
    if (other) other->activateTabWith(chat);
    else ChatTabManager::instance()->openView(chat, player->channel().name());
    QWidget* window = other ? static_cast<QWidget*>(other) : this;
    // It would cover the chat
    if (player->window()->isFullScreen() && player->screen() == window->screen()) FullScreen::leave(player->window());
    bringToFront(window);
}
