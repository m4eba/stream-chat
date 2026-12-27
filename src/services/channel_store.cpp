#include "channel_store.h"
#include "database/channel_dao.h"
#include <QDebug>

ChannelStore* ChannelStore::s_instance = nullptr;

ChannelStore* ChannelStore::instance()
{
    if (!s_instance) {
        s_instance = new ChannelStore();
    }
    return s_instance;
}

ChannelStore::ChannelStore(QObject* parent)
    : QObject(parent)
    , m_channelDao(new ChannelDao(this))
{
}

void ChannelStore::initialize()
{
    if (m_initialized) {
        return;
    }
    m_initialized = true;
    loadChannels();
}

void ChannelStore::loadChannels()
{
    m_channels.clear();
    m_keyToIndex.clear();

    // Load all channels from database
    QList<ChannelRecord> records = m_channelDao->getAllChannels();

    // Group by ChannelKey (platform + channelId), taking first record's data
    QHash<ChannelKey, SidebarChannel> channelMap;

    for (const auto& record : records) {
        ChannelKey key(record.platform, record.channelId);

        if (!channelMap.contains(key)) {
            SidebarChannel sidebar;
            sidebar.dbId = record.id;
            sidebar.key = key;
            sidebar.name = record.name;
            sidebar.displayName = record.displayName;
            sidebar.profileImageUrl = record.profileImageUrl;
            sidebar.isFavorite = record.isFavorite;
            sidebar.sidebarOrder = record.sidebarOrder;
            sidebar.isLive = record.isLive;
            sidebar.viewerCount = record.viewerCount;
            sidebar.gameName = record.gameName;
            sidebar.streamTitle = record.streamTitle;
            // openAccountIds is populated at runtime when tabs are opened

            channelMap[key] = sidebar;
        } else {
            // Take favorite status if any record is favorite
            if (record.isFavorite) {
                channelMap[key].isFavorite = true;
            }
        }
    }

    // Convert to sorted list
    m_channels = channelMap.values();

    // Sort by sidebarOrder
    std::sort(m_channels.begin(), m_channels.end(),
              [](const SidebarChannel& a, const SidebarChannel& b) {
                  return a.sidebarOrder < b.sidebarOrder;
              });

    // Build index lookup
    for (int i = 0; i < m_channels.size(); ++i) {
        m_keyToIndex[m_channels[i].key] = i;
    }

    qDebug() << "[ChannelStore] Loaded" << m_channels.size() << "channels";
}

void ChannelStore::addChannel(const ChannelKey& key, const QString& name,
                               const QString& displayName, const QUrl& profileImageUrl)
{
    if (hasChannel(key)) {
        qDebug() << "[ChannelStore] Channel already exists:" << key.channelId;
        return;
    }

    // Insert into database
    ChannelRecord record;
    record.platform = key.platform;
    record.channelId = key.channelId;
    record.name = name;
    record.displayName = displayName;
    record.profileImageUrl = profileImageUrl;
    record.sidebarOrder = m_channels.size();

    int dbId = m_channelDao->insertChannel(record);
    if (dbId <= 0) {
        qWarning() << "[ChannelStore] Failed to insert channel:" << key.channelId;
        return;
    }

    // Add to our list
    SidebarChannel sidebar;
    sidebar.dbId = dbId;
    sidebar.key = key;
    sidebar.name = name;
    sidebar.displayName = displayName;
    sidebar.profileImageUrl = profileImageUrl;
    sidebar.sidebarOrder = m_channels.size();

    m_channels.append(sidebar);
    m_keyToIndex[key] = m_channels.size() - 1;

    emit channelAdded(key);
}

void ChannelStore::removeChannel(const ChannelKey& key)
{
    qDebug() << "[ChannelStore] removeChannel called for key:" << key.channelId
             << "platform:" << static_cast<int>(key.platform);

    int index = findChannelIndex(key);
    qDebug() << "[ChannelStore] findChannelIndex returned:" << index;

    if (index < 0) {
        qDebug() << "[ChannelStore] Channel not found in store, available keys:";
        for (const auto& ch : m_channels) {
            qDebug() << "  -" << ch.key.channelId << "platform:" << static_cast<int>(ch.key.platform);
        }
        return;
    }

    int dbId = m_channels[index].dbId;

    // Remove from database
    m_channelDao->deleteChannel(dbId);

    // Remove from our list
    m_channels.removeAt(index);
    m_keyToIndex.remove(key);

    // Update indices for remaining channels
    for (int i = index; i < m_channels.size(); ++i) {
        m_keyToIndex[m_channels[i].key] = i;
    }

    emit channelRemoved(key);
}

void ChannelStore::moveChannel(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= m_channels.size() ||
        toIndex < 0 || toIndex >= m_channels.size() ||
        fromIndex == toIndex) {
        return;
    }

    // Move in list
    m_channels.move(fromIndex, toIndex);

    // Update indices and sidebarOrder
    int start = qMin(fromIndex, toIndex);
    int end = qMax(fromIndex, toIndex);
    for (int i = start; i <= end; ++i) {
        m_keyToIndex[m_channels[i].key] = i;
        m_channels[i].sidebarOrder = i;
    }

    saveSidebarOrder();
    emit channelMoved(fromIndex, toIndex);
}

SidebarChannel* ChannelStore::channel(const ChannelKey& key)
{
    int index = findChannelIndex(key);
    if (index < 0) {
        return nullptr;
    }
    return &m_channels[index];
}

const SidebarChannel* ChannelStore::channel(const ChannelKey& key) const
{
    int index = findChannelIndex(key);
    if (index < 0) {
        return nullptr;
    }
    return &m_channels[index];
}

bool ChannelStore::hasChannel(const ChannelKey& key) const
{
    return m_keyToIndex.contains(key);
}

int ChannelStore::indexOf(const ChannelKey& key) const
{
    return m_keyToIndex.value(key, -1);
}

void ChannelStore::setFavorite(const ChannelKey& key, bool favorite)
{
    SidebarChannel* ch = channel(key);
    if (!ch || ch->isFavorite == favorite) {
        return;
    }

    ch->isFavorite = favorite;
    m_channelDao->setChannelFavorite(ch->dbId, favorite);
    emit channelUpdated(key);
}

void ChannelStore::setProfileImageUrl(const ChannelKey& key, const QUrl& url)
{
    SidebarChannel* ch = channel(key);
    if (!ch || url.isEmpty() || ch->profileImageUrl == url) {
        return;
    }

    ch->profileImageUrl = url;
    m_channelDao->updateProfileImageUrl(ch->dbId, url);
    emit channelUpdated(key);
}

void ChannelStore::updateChannelId(const ChannelKey& oldKey, const QString& newChannelId)
{
    int index = findChannelIndex(oldKey);
    if (index < 0) {
        qDebug() << "[ChannelStore] updateChannelId: old key not found:" << oldKey.channelId;
        return;
    }

    // Create new key
    ChannelKey newKey(oldKey.platform, newChannelId);

    // Check if new key already exists (shouldn't happen, but be safe)
    if (m_keyToIndex.contains(newKey)) {
        qWarning() << "[ChannelStore] updateChannelId: new key already exists:" << newChannelId;
        return;
    }

    qDebug() << "[ChannelStore] updateChannelId: updating" << oldKey.channelId << "to" << newChannelId;

    // Update the channel entry
    m_channels[index].key = newKey;

    // Update the index mapping
    m_keyToIndex.remove(oldKey);
    m_keyToIndex[newKey] = index;

    // Database is already updated by ChatTabManager
    // Emit signal so sidebar can re-key the tile
    emit channelKeyChanged(oldKey, newKey);
}

void ChannelStore::setLiveStatus(const ChannelKey& key, bool isLive, int viewerCount,
                                  const QString& gameName, const QString& streamTitle,
                                  const QString& thumbnailUrl, const QString& language)
{
    SidebarChannel* ch = channel(key);
    if (!ch) {
        return;
    }

    ch->thumbnailUrl = thumbnailUrl;
    const bool languageChanged = !language.isEmpty() && ch->language != language;  // Offline: probably still the same
    if (languageChanged) ch->language = language;

    bool changed = ch->isLive != isLive ||
                   ch->viewerCount != viewerCount ||
                   ch->gameName != gameName ||
                   ch->streamTitle != streamTitle;

    if (!changed) {
        if (languageChanged) emit liveStatusChanged(key);
        return;
    }

    ch->isLive = isLive;
    ch->viewerCount = viewerCount;
    ch->gameName = gameName;
    ch->streamTitle = streamTitle;

    // Update in database for persistence across restarts
    m_channelDao->updateLiveStatus(ch->dbId, isLive, viewerCount, gameName, streamTitle);

    emit liveStatusChanged(key);
}

void ChannelStore::markAccountOpen(const ChannelKey& key, int accountId, bool open)
{
    SidebarChannel* ch = channel(key);
    if (!ch) {
        return;
    }

    bool changed = false;
    if (open) {
        if (!ch->openAccountIds.contains(accountId)) {
            ch->openAccountIds.insert(accountId);
            changed = true;
        }
    } else {
        if (ch->openAccountIds.remove(accountId)) {
            changed = true;
        }
    }

    if (changed) {
        emit channelUpdated(key);
    }
}

bool ChannelStore::hasOpenTabs(const ChannelKey& key) const
{
    const SidebarChannel* ch = channel(key);
    return ch && !ch->openAccountIds.isEmpty();
}

QSet<int> ChannelStore::openAccountIds(const ChannelKey& key) const
{
    const SidebarChannel* ch = channel(key);
    return ch ? ch->openAccountIds : QSet<int>();
}

void ChannelStore::markAccountHidden(const ChannelKey& key, int accountId, bool hidden)
{
    SidebarChannel* ch = channel(key);
    if (!ch) {
        return;
    }

    bool changed = false;
    if (hidden) {
        if (!ch->hiddenAccountIds.contains(accountId)) {
            ch->hiddenAccountIds.insert(accountId);
            changed = true;
        }
    } else {
        if (ch->hiddenAccountIds.remove(accountId)) {
            changed = true;
        }
    }

    if (changed) {
        emit channelUpdated(key);
    }
}

bool ChannelStore::hasHiddenTabs(const ChannelKey& key) const
{
    const SidebarChannel* ch = channel(key);
    return ch && !ch->hiddenAccountIds.isEmpty();
}

QSet<int> ChannelStore::hiddenAccountIds(const ChannelKey& key) const
{
    const SidebarChannel* ch = channel(key);
    return ch ? ch->hiddenAccountIds : QSet<int>();
}

int ChannelStore::findChannelIndex(const ChannelKey& key) const
{
    return m_keyToIndex.value(key, -1);
}

void ChannelStore::saveSidebarOrder()
{
    for (int i = 0; i < m_channels.size(); ++i) {
        m_channelDao->updateSidebarOrder(m_channels[i].dbId, i);
    }
}
