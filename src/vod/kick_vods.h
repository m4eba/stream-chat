#ifndef KICK_VODS_H
#define KICK_VODS_H

#include "vod_api.h"

namespace KickVods {

// Kick answers with all VODs at once
void list(const QString& channelId, const QString& channelName, QObject* context, const VodApi::ListHandler& handler);
void find(const QString& id, QObject* context, const VodApi::VodHandler& handler);

VodList parseList(const QJsonDocument& answer);
Vod parse(const QJsonObject& video);
Storyboard storyboard(const Vod& vod);  // Needs the playlist

// Kick makes the sheets only days after the stream. Until then there is a large picture for each minute
Storyboard singlePictures(const Storyboard& sheets);

}  // namespace KickVods

#endif // KICK_VODS_H
