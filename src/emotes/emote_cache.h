#ifndef EMOTE_CACHE_H
#define EMOTE_CACHE_H

#include <QObject>
#include <QHash>
#include <QMutex>
#include "core/models/emote.h"
#include "core/models/platform_type.h"
#include "betterttv_provider.h"
#include "seventv_provider.h"
#include "ffz_provider.h"
#include "twitch_emote_provider.h"
#include "kick_emote_provider.h"

class EmoteCache : public QObject {
    Q_OBJECT

public:
    static EmoteCache* instance();

    // Load emotes for a channel
    void loadGlobalEmotes();
    void loadChannelEmotes(const QString& channelId, PlatformType platform = PlatformType::Twitch);
    void unloadChannelEmotes(const QString& channelId);

    // Disk cache management
    void loadFromDisk();
    void clearDiskCache();

    // Lookup emotes
    Emote findEmote(const QString& code, const QString& channelId = QString()) const;
    QList<Emote> findEmotes(const QString& text, const QString& channelId = QString()) const;

    // Get all emotes for autocomplete
    QList<Emote> getAllEmotes(const QString& channelId = QString()) const;
    QList<Emote> getGlobalEmotes() const;
    QList<Emote> getChannelEmotes(const QString& channelId) const;
    QList<Emote> searchEmotes(const QString& query, const QString& channelId = QString(), int limit = 50) const;

    bool isLoaded() const { return m_globalLoaded; }
    bool isChannelLoaded(const QString& channelId) const;

signals:
    void globalEmotesLoaded();
    void channelEmotesLoaded(const QString& channelId);
    void emoteAdded(const QString& channelId, const Emote& emote);
    void emoteRemoved(const QString& channelId, const QString& emoteId);

private slots:
    void onGlobalEmotesLoaded(const QList<Emote>& emotes);
    void onChannelEmotesLoaded(const QString& channelId, const QList<Emote>& emotes);
    void on7TVEmoteAdded(const QString& channelId, const Emote& emote);
    void on7TVEmoteRemoved(const QString& channelId, const QString& emoteId);

private:
    explicit EmoteCache(QObject* parent = nullptr);
    void addEmotes(const QList<Emote>& emotes, const QString& channelId = QString());
    void removeEmote(const QString& emoteId, const QString& channelId);

    // Disk cache helpers
    QString cacheDir() const;
    QString globalCacheFile() const;
    QString channelCacheFile(const QString& channelId) const;
    void saveGlobalToDisk();
    void saveChannelToDisk(const QString& channelId);
    bool loadGlobalFromDisk();
    bool loadChannelFromDisk(const QString& channelId);

    static EmoteCache* s_instance;

    // Global emotes (keyed by code)
    QHash<QString, Emote> m_globalEmotes;

    // Channel-specific emotes (keyed by channelId, then by code)
    QHash<QString, QHash<QString, Emote>> m_channelEmotes;

    // Providers
    BetterTTVProvider* m_bttvProvider;
    SevenTVProvider* m_7tvProvider;
    FFZProvider* m_ffzProvider;
    TwitchEmoteProvider* m_twitchProvider;
    KickEmoteProvider* m_kickProvider;

    // Loading state
    bool m_globalLoaded = false;
    int m_globalLoadPending = 0;
    QHash<QString, int> m_channelLoadPending;

    mutable QMutex m_mutex;
};

#endif // EMOTE_CACHE_H
