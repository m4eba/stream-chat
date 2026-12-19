#include "vod_api.h"
#include <algorithm>
#include "kick_vods.h"
#include "twitch_vods.h"

void VodApi::list(const ChannelKey& channel, const QString& channelName, const QString& next, QObject* context,
                  const ListHandler& handler)
{
    if (channel.platform == PlatformType::Twitch) TwitchVods::list(channel.channelId, channelName, next, context, handler);
    else if (channel.platform == PlatformType::Kick) KickVods::list(channel.channelId, channelName, context, handler);
    else handler({{}, 0, {}, "Only Twitch and Kick have VODs"});
}

void VodApi::find(PlatformType platform, const QString& id, QObject* context, const VodHandler& handler)
{
    if (platform == PlatformType::Twitch) TwitchVods::find(id, context, handler);
    else if (platform == PlatformType::Kick) KickVods::find(id, context, handler);
    else handler({}, "Only Twitch and Kick have VODs");
}

QString VodApi::unreadableAnswer(PlatformType platform)
{
    return QString("%1 changed its answers, StreamChat needs an update to read them")
        .arg(platform == PlatformType::Kick ? "Kick" : "Twitch");
}

QString VodApi::listError(PlatformType platform, const QList<Vod>& vods, qsizetype entries)
{
    // Without its start, a VOD has no chat
    const bool isReadable = std::any_of(vods.cbegin(), vods.cend(), [](const Vod& vod) { return vod.start.isValid(); });
    return entries == 0 || isReadable ? QString() : unreadableAnswer(platform);
}

void VodApi::loadStoryboard(const Vod& vod, QObject* context, const StoryboardHandler& handler)
{
    if (vod.platform == PlatformType::Twitch) return TwitchVods::loadStoryboard(vod, context, handler);
    if (vod.playlist.isValid()) return handler(KickVods::storyboard(vod));
    find(vod.platform, vod.id, context, [handler](const Vod& found, const QString&) {
        handler(found.isValid() ? std::optional(KickVods::storyboard(found)) : std::nullopt);
    });
}
