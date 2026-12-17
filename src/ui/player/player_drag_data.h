#ifndef PLAYER_DRAG_DATA_H
#define PLAYER_DRAG_DATA_H

#include "core/models/channel.h"
#include <optional>

class QMimeData;
class QDropEvent;

std::optional<Channel> playerDragChannel(const QMimeData* mimeData);
bool acceptPlayerCopy(QDropEvent* event);

#endif
