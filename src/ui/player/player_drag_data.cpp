#include "player_drag_data.h"
#include "core/models/connection_key.h"
#include <QDataStream>
#include <QDropEvent>
#include <QMimeData>

std::optional<Channel> playerDragChannel(const QMimeData* mimeData)
{
    if (!mimeData) return std::nullopt;
    QString format;
    for (const auto* candidate : {"application/x-streamchat-video", "application/x-streamchat-channel",
                                   "application/x-streamchat-pane"}) {
        if (mimeData->hasFormat(candidate)) { format = candidate; break; }
    }
    if (format.isEmpty()) return std::nullopt;

    auto bytes = mimeData->data(format);
    QDataStream stream(&bytes, QIODevice::ReadOnly);
    int platform = -1;
    QString id, name, displayName;
    if (format == "application/x-streamchat-channel") {
        int tabId = 0;
        stream >> tabId >> name >> displayName >> platform;
        id = name;
        if (!stream.atEnd()) {
            int accountId = 0;
            stream >> id >> accountId;
        }
        // Restored tabs can have a channel name before their connection key is populated.
        if (id.isEmpty()) id = name;
    } else {
        int accountId = 0;
        stream >> platform >> id >> accountId >> name;
        displayName = name;
    }
    if (ConnectionKey{PlatformType::Twitch, id, 0}.isQuery()) return std::nullopt;
    if (stream.status() != QDataStream::Ok || id.isEmpty() || name.isEmpty() ||
        (platform != static_cast<int>(PlatformType::Twitch) && platform != static_cast<int>(PlatformType::Kick)))
        return std::nullopt;
    return Channel(id, name, displayName, static_cast<PlatformType>(platform));
}

bool acceptPlayerCopy(QDropEvent* event)
{
    if (!event || !(event->possibleActions() & Qt::CopyAction) || !playerDragChannel(event->mimeData())) {
        if (event) event->ignore();
        return false;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    return true;
}
