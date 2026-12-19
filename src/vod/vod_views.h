#ifndef VOD_VIEWS_H
#define VOD_VIEWS_H

#include "core/models/view_key.h"

// The views of a channel's VODs. Saved layouts contain the IDs
namespace VodViews {

constexpr const char* LIST = "vod-list";
constexpr const char* PLAYER = "vod";
constexpr const char* CHAT = "vod-chat";

inline ViewKey list(PlatformType platform, const QString& channelId)
{
    return {LIST, {platform, channelId, 0}, {}};
}
inline ViewKey player(PlatformType platform, const QString& channelId, const QString& vodId)
{
    return {PLAYER, {platform, channelId, 0}, vodId};
}
inline ViewKey chat(PlatformType platform, const QString& channelId, const QString& vodId)
{
    return {CHAT, {platform, channelId, 0}, vodId};
}
// Empty if the view isn't of a certain VOD
inline QString vodId(const ViewKey& view)
{
    return view.type == PLAYER || view.type == CHAT ? view.argument : QString();
}

}  // namespace VodViews

#endif // VOD_VIEWS_H
