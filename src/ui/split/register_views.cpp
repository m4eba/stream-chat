#include "register_views.h"
#include "chat_pane.h"
#include "services/chat_tab_manager.h"
#include "services/view_types.h"
#include "ui/vod/replay_chat_pane.h"
#include "ui/vod/vod_browser.h"
#include "vod/chat_replay.h"
#include "vod/vod_list_session.h"
#include "vod/vod_views.h"
#ifdef HAVE_MULTIMEDIA
#include "embedded_player_widget.h"
#endif

// The platforms know channels by it. It can differ from the name that is shown
static QString loginOf(const ConnectionKey& channel, const QString& channelName)
{
    const QString login = ChatTabManager::instance()->getChannelForConnection(channel).name();
    return login.isEmpty() ? channelName : login;
}

static void registerVodViews()
{
    ViewType list;
    list.id = VodViews::LIST;
    list.closeText = "Close this list";
    list.title = [](const ViewKey&, const QString& channelName) { return channelName + " VODs"; };
    list.session = [](const ViewKey& key) {
        return VodListSession::get({key.channel.platform, key.channel.channelId});
    };
    list.create = [](const ViewKey& key, const QString& channelName, QWidget* parent) -> PaneView* {
        return new VodBrowser(key.channel, loginOf(key.channel, channelName), parent);
    };
    ViewTypes::add(list);

    ViewType player;
    player.id = VodViews::PLAYER;
    player.closeText = "Close this VOD";
    player.title = [](const ViewKey&, const QString& channelName) { return channelName + " VOD"; };
    player.session = [](const ViewKey& key) { return VodSession::get(key.channel.platform, key.argument); };
#ifdef HAVE_MULTIMEDIA
    player.create = [](const ViewKey& key, const QString& channelName, QWidget* parent) -> PaneView* {
        return new EmbeddedPlayerWidget(key, loginOf(key.channel, channelName), parent);
    };
#endif
    ViewTypes::add(player);

    ViewType chat;
    chat.id = VodViews::CHAT;
    chat.closeText = "Close this chat";
    chat.title = player.title;
    chat.session = [](const ViewKey& key) { return ChatReplay::get(key); };
    chat.create = [](const ViewKey& key, const QString& channelName, QWidget* parent) -> PaneView* {
        return new ReplayChatPane(key, loginOf(key.channel, channelName), parent);
    };
    ViewTypes::add(chat);
}

void registerViews()
{
    ViewType chat;
    chat.id = ViewKey::CHAT;
    chat.closeText = "Close this chat";
    chat.followsChannel = true;
    chat.create = [](const ViewKey& key, const QString& channelName, QWidget* parent) -> PaneView* {
        return new ChatPane(key.channel, channelName, parent);
    };
    ViewTypes::add(chat);

    ViewType video;
    video.id = ViewKey::VIDEO;
    video.closeText = "Close this stream";
    video.followsChannel = true;
#ifdef HAVE_MULTIMEDIA
    video.create = [](const ViewKey& key, const QString& channelName, QWidget* parent) -> PaneView* {
        return new EmbeddedPlayerWidget(key, channelName, parent);
    };
#endif
    ViewTypes::add(video);

    registerVodViews();
}
