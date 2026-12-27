#ifndef EMOTE_CACHE_H
#define EMOTE_CACHE_H

#include <QObject>
#include <QDateTime>
#include <QHash>
#include <QMutex>
#include "core/models/emote.h"
#include "core/models/platform_type.h"
#include "database/account_dao.h"
#include "betterttv_provider.h"
#include "seventv_provider.h"
#include "ffz_provider.h"
#include "twitch_emote_provider.h"
#include "kick_emote_provider.h"
#include "kick_subscriptions.h"
#include <memory>

struct AccountEmoteStatus {
    enum class State {
        Loading,
        Loaded,
        NoLogin,   // Kick only: no login of kick.com, so only subscriptions among setKickChannels() are found
        Rejected,  // The login is not accepted, or lacks the permission
        Failed,    // For now
    };
    State state = State::Loading;
    int count = 0;
};

class EmoteCache : public QObject {
    Q_OBJECT

public:
    explicit EmoteCache(QObject* parent = nullptr);
    static EmoteCache* instance();
    // Deletes the shared instance. Must run before QApplication is destroyed,
    // because the network thread of the Twitch provider still uses it.
    static void shutdown();

    // Load emotes for a channel
    void loadGlobalEmotes();
    void loadChannelEmotes(const QString& channelId, PlatformType platform = PlatformType::Twitch);
    void unloadChannelEmotes(const QString& channelId);
    // Loads them and keeps them as long as somebody holds the result, even if they are unloaded
    // because the chats of the channel are closed
    std::shared_ptr<void> keepChannelEmotes(const QString& channelId, PlatformType platform);

    // Emotes accounts may use in any channel. Loads new accounts and those
    // whose token changed, and forgets accounts that are gone. Kick only lists
    // them for a login of kick.com (AccountDao::kickSession). Without one, they
    // are those of the subscribed channels among setKickChannels().
    void setAccounts(const QList<AccountRecord>& accounts);
    void setKickChannels(const QStringList& names);
    // Loads an account's emotes again if the last attempt failed or is old
    void refreshAccountEmotes(int accountId, const QString& openChannel = {});
    // One section per channel; emotes without a channel have an empty title
    QList<EmoteSection> accountEmotes(int accountId) const;
    bool accountNeedsSignIn(int accountId) const;
    AccountEmoteStatus accountEmoteStatus(int accountId) const;
    // False for subscriber emotes of a Kick channel the account is known not to be subscribed to
    bool mayUse(const Emote& emote, const QString& channelId, int accountId) const;
    bool isGlobalKickEmote(const Emote& emote) const { return m_kickProvider->isGlobal(emote); }

    // Disk cache management
    void loadFromDisk();
    void clearDiskCache();

    // Lookup emotes; an account adds the emotes only it may use
    Emote findEmote(const QString& code, const QString& channelId = QString(), int accountId = 0) const;
    QList<Emote> findEmotes(const QString& text, const QString& channelId = QString()) const;

    // Get all emotes for autocomplete
    QList<Emote> getAllEmotes(const QString& channelId = QString()) const;
    QList<Emote> getGlobalEmotes() const;
    QList<Emote> getChannelEmotes(const QString& channelId) const;
    QList<Emote> searchEmotes(const QString& query, const QString& channelId = QString(), int limit = 50,
                              int accountId = 0) const;

    bool isLoaded() const { return m_globalLoaded; }
    bool isChannelLoaded(const QString& channelId) const;

signals:
    void globalEmotesLoaded();
    void channelEmotesLoaded(const QString& channelId);
    void accountEmotesChanged(int accountId);
    void emoteAdded(const QString& channelId, const Emote& emote);
    void emoteRemoved(const QString& channelId, const QString& emoteId);

private slots:
    void onGlobalEmotesLoaded(const QList<Emote>& emotes);
    void onChannelEmotesLoaded(const QString& channelId, const QList<Emote>& emotes);
    void on7TVEmoteAdded(const QString& channelId, const Emote& emote);
    void on7TVEmoteRemoved(const QString& channelId, const QString& emoteId);

private:
    struct AccountEmotes {
        PlatformType platform = PlatformType::Twitch;
        QString userId;
        QString username;     // Only for Kick
        QString accessToken;  // The session of kick.com for Kick
        QList<EmoteSection> sections;
        QDateTime loadedAt;
        bool loading = false;
        bool needsSignIn = false;
        bool isRejected = false;  // The login isn't accepted. That of kick.com isn't tried again
    };
    void fetchAccountEmotes(AccountEmotes& account);
    void checkKickSubscriptions(const QString& openChannel = {});
    void onKickSubscriptionsChanged(const QString& username);
    bool isLocked(const Emote& emote, const QString& channelId, int accountId) const;  // With m_mutex held
    void onUserEmotesLoaded(const QString& accessToken, const QList<EmoteSection>& sections);
    void onUserEmotesFailed(const QString& accessToken, bool needsSignIn);

    void addEmotes(const QList<Emote>& emotes, const QString& channelId = QString());
    void releaseChannelEmotes(const QString& channelId);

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

    // Emotes of each account, keyed by account id
    QHash<int, AccountEmotes> m_accountEmotes;

    // Providers
    BetterTTVProvider* m_bttvProvider;
    SevenTVProvider* m_7tvProvider;
    FFZProvider* m_ffzProvider;
    TwitchEmoteProvider* m_twitchProvider;
    KickEmoteProvider* m_kickProvider;
    KickSubscriptions* m_kickSubscriptions;
    QStringList m_kickChannels;

    // Loading state
    bool m_globalLoaded = false;
    int m_globalLoadPending = 0;
    QHash<QString, int> m_channelLoadPending;

    struct KeptChannel {
        int holders = 0;
        bool isOnlyKept = false;  // No chat needs the emotes, so they go with the last holder
    };
    QHash<QString, KeptChannel> m_keptChannels;

    mutable QMutex m_mutex;
};

#endif // EMOTE_CACHE_H
