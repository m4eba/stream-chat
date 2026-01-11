#ifndef TWITCH_VIDEO_API_H
#define TWITCH_VIDEO_API_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QUrl>

struct StreamQuality {
    QString quality;       // e.g., "1080p60 (source)", "720p60", "480p"
    QString resolution;    // e.g., "1920x1080"
    QString url;           // Direct m3u8 URL
    int bandwidth = 0;
    QString codecs;
    double frameRate = 0.0;
};

class TwitchVideoApi : public QObject {
    Q_OBJECT

public:
    explicit TwitchVideoApi(QObject* parent = nullptr);

    // Set optional OAuth video token for ad-free viewing (from browser cookies)
    void setOAuthVideoToken(const QString& token);

    // Fetch stream playlist URLs for a channel
    void getStreamPlaylist(const QString& channelName);

    // Fetch VOD playlist URLs
    void getVodPlaylist(const QString& vodId);

signals:
    void streamPlaylistReceived(const QString& channelName, const QList<StreamQuality>& qualities);
    void vodPlaylistReceived(const QString& vodId, const QList<StreamQuality>& qualities);
    void errorOccurred(const QString& error);

private slots:
    void onAccessTokenReceived(QNetworkReply* reply, bool isVod, const QString& id);
    void onPlaylistReceived(QNetworkReply* reply, bool isVod, const QString& id);

private:
    void requestAccessToken(const QString& id, bool isVod);
    void requestPlaylist(const QString& id, bool isVod, const QString& token, const QString& signature);
    QList<StreamQuality> parseM3u8Playlist(const QString& content);

    QNetworkAccessManager* m_networkManager;
    QString m_oauthVideoToken;

    // Twitch GraphQL client ID (used by web player)
    static const QString CLIENT_ID;
    static const QString GQL_URL;
    static const QString USHER_URL;
};

#endif // TWITCH_VIDEO_API_H
