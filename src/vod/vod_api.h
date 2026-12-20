#ifndef VOD_API_H
#define VOD_API_H

#include <QObject>
#include <functional>
#include <optional>
#include "core/models/channel_key.h"
#include "core/models/vod.h"

struct VodList {
    QList<Vod> vods;    // Newest first
    int total = -1;     // Of the channel. -1: unknown
    QString next;       // For the request after this one. Empty: these were the oldest
    QString error;
};

/**
 * The VODs of the platforms. Nothing is called any more when the context is gone.
 */
namespace VodApi {

using ListHandler = std::function<void(const VodList& list)>;
using VodHandler = std::function<void(const Vod& vod, const QString& error)>;
// Invalid if there is none, empty if it can't be loaded now
using StoryboardHandler = std::function<void(const std::optional<Storyboard>& storyboard)>;

void list(const ChannelKey& channel, const QString& channelName, const QString& next, QObject* context,
          const ListHandler& handler);
void find(PlatformType platform, const QString& id, QObject* context, const VodHandler& handler);
// The private APIs of the platforms can change at any time
QString unreadableAnswer(PlatformType platform);
// Tells if an answer had VODs, but none of them could be read. Empty if it is fine
QString listError(PlatformType platform, const QList<Vod>& vods, qsizetype entries);

void loadStoryboard(const Vod& vod, QObject* context, const StoryboardHandler& handler);

}  // namespace VodApi

#endif // VOD_API_H
