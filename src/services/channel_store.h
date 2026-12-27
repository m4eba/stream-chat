#ifndef CHANNEL_STORE_H
#define CHANNEL_STORE_H

#include <QObject>
#include <QList>
#include <QHash>
#include <QSet>
#include <QUrl>
#include "core/models/channel_key.h"
#include "core/models/connection_state.h"

class ChannelDao;

/**
 * Data for a sidebar channel entry.
 * One entry per unique channel (platform + channelId), independent of accounts.
 */
struct SidebarChannel {
    int dbId = 0;
    ChannelKey key;
    QString name;
    QString displayName;
    QUrl profileImageUrl;
    bool isFavorite = false;
    int sidebarOrder = 0;

    // Runtime state (not persisted in DB)
    bool isLive = false;
    int viewerCount = 0;
    QString gameName;
    QString streamTitle;
    QString thumbnailUrl;       // May contain {width} and {height}
    QString language;           // Code, as the streamer has set it. Empty if it was never live
    QSet<int> openAccountIds;   // Which accounts have visible tabs for this channel
    QSet<int> hiddenAccountIds;  // Which accounts have hidden (background) tabs
};

/**
 * Manages the sidebar channel list, independent of tabs.
 *
 * - Channels persist in sidebar even when all tabs are closed
 * - Provides unique channel entries (one per platform + channelId)
 * - Tracks which accounts have open tabs for each channel
 */
class ChannelStore : public QObject {
    Q_OBJECT

public:
    static ChannelStore* instance();

    // Initialize and load channels from database
    void initialize();

    // Channel management
    void addChannel(const ChannelKey& key, const QString& name,
                    const QString& displayName, const QUrl& profileImageUrl = QUrl());
    void removeChannel(const ChannelKey& key);
    void moveChannel(int fromIndex, int toIndex);

    // Accessors
    const QList<SidebarChannel>& channels() const { return m_channels; }
    SidebarChannel* channel(const ChannelKey& key);
    const SidebarChannel* channel(const ChannelKey& key) const;
    bool hasChannel(const ChannelKey& key) const;
    int channelCount() const { return m_channels.size(); }
    int indexOf(const ChannelKey& key) const;

    // Properties
    void setFavorite(const ChannelKey& key, bool favorite);
    void setProfileImageUrl(const ChannelKey& key, const QUrl& url);
    void updateChannelId(const ChannelKey& oldKey, const QString& newChannelId);

    // Live status (runtime only)
    void setLiveStatus(const ChannelKey& key, bool isLive, int viewerCount,
                       const QString& gameName = QString(), const QString& streamTitle = QString(),
                       const QString& thumbnailUrl = QString(), const QString& language = QString());

    // Track open tabs (runtime only)
    void markAccountOpen(const ChannelKey& key, int accountId, bool open);
    void markAccountHidden(const ChannelKey& key, int accountId, bool hidden);
    bool hasOpenTabs(const ChannelKey& key) const;
    bool hasHiddenTabs(const ChannelKey& key) const;
    QSet<int> openAccountIds(const ChannelKey& key) const;
    QSet<int> hiddenAccountIds(const ChannelKey& key) const;

signals:
    void channelAdded(const ChannelKey& key);
    void channelRemoved(const ChannelKey& key);
    void channelMoved(int fromIndex, int toIndex);
    void channelUpdated(const ChannelKey& key);
    void channelKeyChanged(const ChannelKey& oldKey, const ChannelKey& newKey);
    void liveStatusChanged(const ChannelKey& key);

private:
    explicit ChannelStore(QObject* parent = nullptr);
    ~ChannelStore() = default;

    void loadChannels();
    void saveSidebarOrder();
    int findChannelIndex(const ChannelKey& key) const;

    QList<SidebarChannel> m_channels;
    QHash<ChannelKey, int> m_keyToIndex;  // Fast lookup
    ChannelDao* m_channelDao = nullptr;
    bool m_initialized = false;

    static ChannelStore* s_instance;
};

#endif // CHANNEL_STORE_H
