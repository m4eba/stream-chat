#include "emote_cache.h"
#include "core/logging.h"
#include <QMutexLocker>
#include <QDateTime>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

// Disk cache implementation

QString EmoteCache::cacheDir() const
{
    QString path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/emotes";
    QDir().mkpath(path);
    return path;
}

QString EmoteCache::globalCacheFile() const
{
    return cacheDir() + "/global.json";
}

QString EmoteCache::channelCacheFile(const QString& channelId) const
{
    return cacheDir() + "/channel_" + channelId + ".json";
}

void EmoteCache::loadFromDisk()
{
    qCDebug(lcEmotes) << "[EmoteCache] Loading emotes from disk cache...";

    if (loadGlobalFromDisk()) {
        qCDebug(lcEmotes) << "[EmoteCache] Loaded" << m_globalEmotes.size() << "global emotes from disk";
    }

    // Load channel emotes for any channels we have cached
    QDir dir(cacheDir());
    QStringList filters;
    filters << "channel_*.json";
    dir.setNameFilters(filters);

    for (const QString& filename : dir.entryList()) {
        QString channelId = filename.mid(8); // Remove "channel_"
        channelId.chop(5); // Remove ".json"
        if (loadChannelFromDisk(channelId)) {
            qCDebug(lcEmotes) << "[EmoteCache] Loaded" << m_channelEmotes[channelId].size()
                              << "channel emotes from disk for" << channelId;
        }
    }
}

void EmoteCache::clearDiskCache()
{
    QDir dir(cacheDir());
    dir.removeRecursively();
    dir.mkpath(".");
    qCDebug(lcEmotes) << "[EmoteCache] Disk cache cleared";
}

void EmoteCache::saveGlobalToDisk()
{
    QMutexLocker locker(&m_mutex);

    QJsonArray arr;
    for (const Emote& emote : m_globalEmotes) {
        arr.append(emote.toJson());
    }

    QJsonObject root;
    root["version"] = 1;
    root["timestamp"] = QDateTime::currentSecsSinceEpoch();
    root["emotes"] = arr;

    QFile file(globalCacheFile());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        qCDebug(lcEmotes) << "[EmoteCache] Saved" << m_globalEmotes.size() << "global emotes to disk";
    }
}

void EmoteCache::saveChannelToDisk(const QString& channelId)
{
    QMutexLocker locker(&m_mutex);

    if (!m_channelEmotes.contains(channelId)) return;

    QJsonArray arr;
    for (const Emote& emote : m_channelEmotes[channelId]) {
        arr.append(emote.toJson());
    }

    QJsonObject root;
    root["version"] = 1;
    root["timestamp"] = QDateTime::currentSecsSinceEpoch();
    root["channelId"] = channelId;
    root["emotes"] = arr;

    QFile file(channelCacheFile(channelId));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        qCDebug(lcEmotes) << "[EmoteCache] Saved" << m_channelEmotes[channelId].size()
                          << "channel emotes to disk for" << channelId;
    }
}

bool EmoteCache::loadGlobalFromDisk()
{
    QFile file(globalCacheFile());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonObject root = doc.object();

    // Check cache age (expire after 24 hours)
    qint64 timestamp = root["timestamp"].toVariant().toLongLong();
    qint64 age = QDateTime::currentSecsSinceEpoch() - timestamp;
    if (age > 86400) { // 24 hours
        qCDebug(lcEmotes) << "[EmoteCache] Global disk cache expired (age:" << age << "s)";
        return false;
    }

    QJsonArray arr = root["emotes"].toArray();
    QMutexLocker locker(&m_mutex);

    for (const QJsonValue& val : arr) {
        Emote emote = Emote::fromJson(val.toObject());
        if (emote.isValid()) {
            m_globalEmotes.insert(emote.code(), emote);
        }
    }

    // Note: We don't set m_globalLoaded here because we want the network refresh to complete
    // The UI can use cached emotes immediately, but fresh ones will arrive later

    return !m_globalEmotes.isEmpty();
}

bool EmoteCache::loadChannelFromDisk(const QString& channelId)
{
    QFile file(channelCacheFile(channelId));
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonObject root = doc.object();

    // Check cache age (expire after 24 hours)
    qint64 timestamp = root["timestamp"].toVariant().toLongLong();
    qint64 age = QDateTime::currentSecsSinceEpoch() - timestamp;
    if (age > 86400) { // 24 hours
        qCDebug(lcEmotes) << "[EmoteCache] Channel disk cache expired for" << channelId;
        return false;
    }

    QJsonArray arr = root["emotes"].toArray();
    QMutexLocker locker(&m_mutex);

    for (const QJsonValue& val : arr) {
        Emote emote = Emote::fromJson(val.toObject());
        if (emote.isValid()) {
            m_channelEmotes[channelId].insert(emote.code(), emote);
        }
    }

    return !m_channelEmotes[channelId].isEmpty();
}
