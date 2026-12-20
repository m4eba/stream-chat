#ifndef TWITCH_VODS_H
#define TWITCH_VODS_H

#include <QJsonValue>
#include "vod_api.h"

/**
 * Twitch's website API lists the newest 100 VODs. The official API has the older
 * ones, it is reached through the proxy.
 */
namespace TwitchVods {

using JsonHandler = std::function<void(const QJsonValue& data, const QString& error)>;

// A request to the website's API: one query, or an array of them
void query(const QJsonValue& body, QObject* context, const JsonHandler& handler);
QJsonObject request(const QString& query, const QJsonObject& variables);

void list(const QString& channelId, const QString& channelName, const QString& next, QObject* context,
          const VodApi::ListHandler& handler);
void find(const QString& id, QObject* context, const VodApi::VodHandler& handler);
void loadStoryboard(const Vod& vod, QObject* context, const VodApi::StoryboardHandler& handler);

Vod parse(const QJsonObject& video);
Storyboard parseStoryboard(const QByteArray& json, const QUrl& url);

}  // namespace TwitchVods

#endif // TWITCH_VODS_H
