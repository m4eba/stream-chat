#ifndef KICK_VIDEO_API_H
#define KICK_VIDEO_API_H

#include <QObject>
#include <QList>
#include "providers/twitch/twitch_video_api.h" // For StreamQuality struct

class KickVideoApi : public QObject {
    Q_OBJECT

public:
    explicit KickVideoApi(QObject* parent = nullptr);

    // Fetch stream playlist URLs for a channel
    void getStreamPlaylist(const QString& channelName);

    // Fetch VOD playlist URLs
    void getVodPlaylist(const QString& vodId);

signals:
    void streamPlaylistReceived(const QString& channelName, const QList<StreamQuality>& qualities);
    void vodPlaylistReceived(const QString& vodId, const QList<StreamQuality>& qualities);
    void errorOccurred(const QString& error);

private:
    void onChannelInfoReceived(const QString& channelName, const QString& jsonResponse);
    void onMasterPlaylistReceived(const QString& channelName, const QString& playlistContent);
    QList<StreamQuality> parseM3u8Playlist(const QString& content);
};

#endif // KICK_VIDEO_API_H
