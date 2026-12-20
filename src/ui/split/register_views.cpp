#include "register_views.h"
#include "chat_pane.h"
#include "services/chat_tab_manager.h"
#include "services/view_types.h"
#include "ui/search/filter_view.h"
#include "ui/search/filter_window.h"
#include "ui/search/history_view.h"
#include "ui/search/search_style.h"
#include "ui/views/model_status_view.h"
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

    // The argument of both is the query as typed
    ViewType search;
    search.id = MessageQuery::SEARCH_VIEW;
    search.closeText = "Close this search";
    search.icon = SEARCH_ICON;
    search.title = [](const ViewKey& key, const QString&) { return MessageQuery(key.argument).shortTitle(); };
    search.toolTip = [](const ViewKey& key) { return "Log search: " + MessageQuery(key.argument).title(); };
    search.session = [](const ViewKey& key) { return SearchSession::get(key.argument); };
    search.create = [](const ViewKey& key, const QString&, QWidget* parent) -> PaneView* {
        return new HistoryView(MessageQuery(key.argument), parent);
    };
    ViewTypes::add(search);

    const auto filterQuery = [](const ViewKey& key) { return MessageQuery(key.argument, MessageQuery::Kind::Filter); };
    ViewType filter;
    filter.id = MessageQuery::FILTER_VIEW;
    filter.closeText = "Close this filter";
    filter.icon = FILTER_ICON;
    filter.title = [=](const ViewKey& key, const QString&) { return filterQuery(key).shortTitle(); };
    filter.toolTip = [=](const ViewKey& key) { return "Filter: " + filterQuery(key).title(); };
    filter.session = [](const ViewKey& key) { return LiveFilters::instance()->get(key.argument); };
    filter.create = [=](const ViewKey& key, const QString&, QWidget* parent) -> PaneView* {
        auto* view = new FilterView(filterQuery(key), parent);
        QObject::connect(view, &FilterView::userFilterRequested, view, [view](const MessageQuery& user, const QPoint& globalPos) {
            FilterWindow::open(view, user, globalPos);
        });
        return view;
    };
    ViewTypes::add(filter);
    ViewType modelStatus;
    modelStatus.id = ModelStatusView::TYPE;
    modelStatus.closeText = "Close this page";
    modelStatus.title = [](const ViewKey&, const QString&) { return QString("Model Status"); };
    modelStatus.create = [](const ViewKey&, const QString&, QWidget* parent) -> PaneView* {
        return new ModelStatusView(parent);
    };
    ViewTypes::add(modelStatus);
}
