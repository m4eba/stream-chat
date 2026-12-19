#ifndef PLAYED_VIDEO_H
#define PLAYED_VIDEO_H

#include <optional>
#include "core/models/channel.h"

class QMimeData;

// What a player shows: the stream of a channel, or one of its VODs
struct PlayedVideo {
    Channel channel;
    QString vodId;  // Empty: the stream

    PlayedVideo(const Channel& channel, const QString& vodId = {}) : channel(channel), vodId(vodId) {}

    // Also from chats, which stand for what they belong to
    static std::optional<PlayedVideo> fromDrag(const QMimeData* mimeData);
};

#endif // PLAYED_VIDEO_H
