#include "channel_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

ChannelDao::ChannelDao(QObject* parent)
    : QObject(parent)
{
}

QList<ChannelRecord> ChannelDao::getAllChannels()
{
    QList<ChannelRecord> channels;
    QSqlQuery query(Database::instance()->db());

    query.exec("SELECT id, platform, channel_id, name, display_name, is_live, viewer_count, "
               "game_name, stream_title, profile_image_url, is_favorite, sidebar_order "
               "FROM channels ORDER BY sidebar_order");

    while (query.next()) {
        ChannelRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.channelId = query.value(2).toString();
        record.name = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.isLive = query.value(5).toBool();
        record.viewerCount = query.value(6).toInt();
        record.gameName = query.value(7).toString();
        record.streamTitle = query.value(8).toString();
        record.profileImageUrl = QUrl(query.value(9).toString());
        record.isFavorite = query.value(10).toBool();
        record.sidebarOrder = query.value(11).toInt();
        channels.append(record);
    }

    return channels;
}

QList<ChannelRecord> ChannelDao::getFavoriteChannels()
{
    QList<ChannelRecord> channels;
    QSqlQuery query(Database::instance()->db());

    query.exec("SELECT id, platform, channel_id, name, display_name, is_live, viewer_count, "
               "game_name, stream_title, profile_image_url, is_favorite, sidebar_order "
               "FROM channels WHERE is_favorite = 1 ORDER BY name");

    while (query.next()) {
        ChannelRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.channelId = query.value(2).toString();
        record.name = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.isLive = query.value(5).toBool();
        record.viewerCount = query.value(6).toInt();
        record.gameName = query.value(7).toString();
        record.streamTitle = query.value(8).toString();
        record.profileImageUrl = QUrl(query.value(9).toString());
        record.isFavorite = query.value(10).toBool();
        record.sidebarOrder = query.value(11).toInt();
        channels.append(record);
    }

    return channels;
}

ChannelRecord ChannelDao::getChannelById(int id)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, channel_id, name, display_name, is_live, viewer_count, "
                  "game_name, stream_title, profile_image_url, is_favorite, sidebar_order "
                  "FROM channels WHERE id = ?");
    query.addBindValue(id);
    query.exec();

    if (query.next()) {
        ChannelRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.channelId = query.value(2).toString();
        record.name = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.isLive = query.value(5).toBool();
        record.viewerCount = query.value(6).toInt();
        record.gameName = query.value(7).toString();
        record.streamTitle = query.value(8).toString();
        record.profileImageUrl = QUrl(query.value(9).toString());
        record.isFavorite = query.value(10).toBool();
        record.sidebarOrder = query.value(11).toInt();
        return record;
    }

    return ChannelRecord();
}

QString ChannelDao::kickChannelName(const QString& channelId)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare("SELECT channel_name FROM kick_channel_cache WHERE channel_id = ? AND channel_name != channel_id "
                  "ORDER BY cached_at DESC");
    query.addBindValue(channelId);
    return query.exec() && query.next() ? query.value(0).toString() : QString();
}

ChannelRecord ChannelDao::getChannelByChannelId(PlatformType platform, const QString& channelId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, channel_id, name, display_name, is_live, viewer_count, "
                  "game_name, stream_title, profile_image_url, is_favorite, sidebar_order "
                  "FROM channels WHERE platform = ? AND channel_id = ?");
    query.addBindValue(platformTypeToString(platform));
    query.addBindValue(channelId);
    query.exec();

    if (query.next()) {
        ChannelRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.channelId = query.value(2).toString();
        record.name = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.isLive = query.value(5).toBool();
        record.viewerCount = query.value(6).toInt();
        record.gameName = query.value(7).toString();
        record.streamTitle = query.value(8).toString();
        record.profileImageUrl = QUrl(query.value(9).toString());
        record.isFavorite = query.value(10).toBool();
        record.sidebarOrder = query.value(11).toInt();
        return record;
    }

    return ChannelRecord();
}

int ChannelDao::insertChannel(const ChannelRecord& channel)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("INSERT INTO channels (platform, channel_id, name, display_name, is_live, "
                  "viewer_count, game_name, stream_title, profile_image_url, is_favorite, "
                  "sidebar_order) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(platformTypeToString(channel.platform));
    query.addBindValue(channel.channelId);
    query.addBindValue(channel.name);
    query.addBindValue(channel.displayName);
    query.addBindValue(channel.isLive ? 1 : 0);
    query.addBindValue(channel.viewerCount);
    query.addBindValue(channel.gameName);
    query.addBindValue(channel.streamTitle);
    query.addBindValue(channel.profileImageUrl.toString());
    query.addBindValue(channel.isFavorite ? 1 : 0);
    query.addBindValue(channel.sidebarOrder);

    if (!query.exec()) {
        qWarning() << "Failed to insert channel:" << query.lastError().text();
        return -1;
    }

    int id = query.lastInsertId().toInt();
    emit channelsChanged();
    return id;
}

bool ChannelDao::updateChannel(const ChannelRecord& channel)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET name = ?, display_name = ?, is_live = ?, viewer_count = ?, "
                  "game_name = ?, stream_title = ?, profile_image_url = ?, is_favorite = ?, "
                  "sidebar_order = ?, updated_at = strftime('%s', 'now') "
                  "WHERE id = ?");
    query.addBindValue(channel.name);
    query.addBindValue(channel.displayName);
    query.addBindValue(channel.isLive ? 1 : 0);
    query.addBindValue(channel.viewerCount);
    query.addBindValue(channel.gameName);
    query.addBindValue(channel.streamTitle);
    query.addBindValue(channel.profileImageUrl.toString());
    query.addBindValue(channel.isFavorite ? 1 : 0);
    query.addBindValue(channel.sidebarOrder);
    query.addBindValue(channel.id);

    if (!query.exec()) {
        qWarning() << "Failed to update channel:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

bool ChannelDao::deleteChannel(int id)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM channels WHERE id = ?");
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to delete channel:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

bool ChannelDao::setChannelFavorite(int id, bool favorite)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET is_favorite = ?, updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(favorite ? 1 : 0);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update channel favorite status:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

bool ChannelDao::updateSidebarOrder(int id, int order)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET sidebar_order = ? WHERE id = ?");
    query.addBindValue(order);
    query.addBindValue(id);

    return query.exec();
}

bool ChannelDao::updateLiveStatus(int id, bool isLive, int viewerCount, const QString& gameName, const QString& streamTitle)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET is_live = ?, viewer_count = ?, game_name = ?, stream_title = ?, "
                  "updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(isLive ? 1 : 0);
    query.addBindValue(viewerCount);
    query.addBindValue(gameName);
    query.addBindValue(streamTitle);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update live status:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

bool ChannelDao::updateProfileImageUrl(int id, const QUrl& url)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET profile_image_url = ?, updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(url.toString());
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update profile image:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

bool ChannelDao::updateChannelId(int id, const QString& newChannelId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE channels SET channel_id = ?, updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(newChannelId);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update channel ID:" << query.lastError().text();
        return false;
    }

    emit channelsChanged();
    return true;
}

Channel ChannelDao::toChannel(const ChannelRecord& record)
{
    Channel channel(record.channelId, record.name, record.displayName, record.platform);
    channel.setLive(record.isLive);
    channel.setViewerCount(record.viewerCount);
    channel.setGameName(record.gameName);
    channel.setStreamTitle(record.streamTitle);
    channel.setProfileImageUrl(record.profileImageUrl);
    channel.setFavorite(record.isFavorite);
    return channel;
}
