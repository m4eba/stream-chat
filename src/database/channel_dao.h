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
    bool isOpen = false;
    int tabOrder = 0;
    int accountId = 0;
};

class ChannelDao : public QObject {
    Q_OBJECT

public:
    explicit ChannelDao(QObject* parent = nullptr);

    QList<ChannelRecord> getAllChannels();
    QList<ChannelRecord> getOpenChannels();
    QList<ChannelRecord> getFavoriteChannels();
    ChannelRecord getChannelById(int id);
    ChannelRecord getChannelByChannelId(PlatformType platform, const QString& channelId);
    ChannelRecord getChannelByChannelIdAndAccount(PlatformType platform, const QString& channelId, int accountId);

    int insertChannel(const ChannelRecord& channel);
    bool updateChannel(const ChannelRecord& channel);
    bool deleteChannel(int id);

    bool setChannelOpen(int id, bool open);
    bool setChannelFavorite(int id, bool favorite);
    bool updateTabOrder(int id, int order);
    bool updateLiveStatus(int id, bool isLive, int viewerCount, const QString& gameName, const QString& streamTitle);
    bool updateChannelId(int id, const QString& newChannelId);

    Channel toChannel(const ChannelRecord& record);

signals:
    void channelsChanged();
    void openChannelsChanged();
};

#endif // CHANNEL_DAO_H
