#include "played_video.h"
#include "player_drag_data.h"
#include "ui/split/view_drag.h"
#include "vod/vod_views.h"

std::optional<PlayedVideo> PlayedVideo::fromDrag(const QMimeData* mimeData)
{
    const auto channel = playerDragChannel(mimeData);
    if (!channel) return std::nullopt;
    const auto dragged = ViewDrag::read(mimeData);
    return PlayedVideo(*channel, dragged ? VodViews::vodId(dragged->view) : QString());
}
