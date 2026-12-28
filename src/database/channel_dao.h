#ifndef CHANNEL_DAO_H
#define CHANNEL_DAO_H

#include <QObject>
#include <QList>
#include "core/models/channel.h"
#include "core/models/platform_type.h"

struct ChannelRecord {
    int id = 0;
    PlatformType platform = PlatformType::Twitch;
    QString channelId;
    QString name;
    QString displayName;
    bool isLive = false;
    int viewerCount = 0;
    QString gameName;
    QString streamTitle;
    QUrl profileImageUrl;
    bool isFavorite = false;
    int sidebarOrder = 0;
};

class ChannelDao : public QObject {
    Q_OBJECT

public:
    explicit ChannelDao(QObject* parent = nullptr);

    QList<ChannelRecord> getAllChannels();
    QList<ChannelRecord> getFavoriteChannels();
    ChannelRecord getChannelById(int id);
    ChannelRecord getChannelByChannelId(PlatformType platform, const QString& channelId);
    QString kickChannelName(const QString& channelId);  // Of a chat that was open before, else empty

    int insertChannel(const ChannelRecord& channel);
    bool updateChannel(const ChannelRecord& channel);
    bool deleteChannel(int id);

    bool setChannelFavorite(int id, bool favorite);
    bool updateSidebarOrder(int id, int order);
    bool updateLiveStatus(int id, bool isLive, int viewerCount, const QString& gameName, const QString& streamTitle);
    bool updateProfileImageUrl(int id, const QUrl& url);
    bool updateChannelId(int id, const QString& newChannelId);

    Channel toChannel(const ChannelRecord& record);

signals:
    void channelsChanged();
};

#endif // CHANNEL_DAO_H
