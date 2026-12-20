#include "register_views.h"
#include "chat_pane.h"
#include "services/view_types.h"
#include "ui/search/filter_view.h"
#include "ui/search/filter_window.h"
#include "ui/search/history_view.h"
#include "ui/search/search_style.h"
#include "ui/views/model_status_view.h"
#ifdef HAVE_MULTIMEDIA
#include "embedded_player_widget.h"
#endif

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
        return new EmbeddedPlayerWidget(key.channel, channelName, parent);
    };
#endif
    ViewTypes::add(video);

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
