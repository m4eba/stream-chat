#include "register_views.h"
#include "chat_pane.h"
#include "services/view_types.h"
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

    ViewType modelStatus;
    modelStatus.id = ModelStatusView::TYPE;
    modelStatus.closeText = "Close this page";
    modelStatus.title = [](const ViewKey&, const QString&) { return QString("Model Status"); };
    modelStatus.create = [](const ViewKey&, const QString&, QWidget* parent) -> PaneView* {
        return new ModelStatusView(parent);
    };
    ViewTypes::add(modelStatus);
}
