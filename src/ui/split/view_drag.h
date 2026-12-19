#ifndef VIEW_DRAG_H
#define VIEW_DRAG_H

#include "core/models/channel.h"
#include "core/models/view_key.h"
#include <QUuid>
#include <optional>

class QMimeData;

// A view that is dragged from a pane, a tab, the sidebar or a player
struct DraggedView {
    ViewKey view;
    QString channelName;
    QUuid nodeId;    // The pane it comes from, if any
    int tabId = -1;  // The tab it comes from, if a whole tab is dragged
};

// The only place that knows the drag formats. Players read the channel with playerDragChannel().
namespace ViewDrag {
// Quick check for drag enter and move events
bool accepts(const QMimeData* mimeData);
std::optional<DraggedView> read(const QMimeData* mimeData);

void write(QMimeData* mimeData, const DraggedView& dragged);
void writeTab(QMimeData* mimeData, int tabId, const ViewKey& view, const Channel& channel);
}

#endif // VIEW_DRAG_H
