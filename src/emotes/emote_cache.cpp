#include "emote_cache.h"
#include "core/logging.h"
#include <QMutexLocker>
#include <QPointer>

EmoteCache* EmoteCache::s_instance = nullptr;

EmoteCache* EmoteCache::instance()
{
    if (!s_instance) {
        s_instance = new EmoteCache();
    }
    return s_instance;
}

void EmoteCache::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

EmoteCache::EmoteCache(QObject* parent)
    : QObject(parent)
    , m_bttvProvider(new BetterTTVProvider(this))
    , m_7tvProvider(new SevenTVProvider(this))
    , m_ffzProvider(new FFZProvider(this))
    , m_twitchProvider(new TwitchEmoteProvider(this))
    , m_kickProvider(new KickEmoteProvider(this))
    , m_kickSubscriptions(new KickSubscriptions(m_kickProvider, this))
{
    // Connect BTTV signals
    connect(m_bttvProvider, &BetterTTVProvider::globalEmotesLoaded,
            this, &EmoteCache::onGlobalEmotesLoaded);
    connect(m_bttvProvider, &BetterTTVProvider::channelEmotesLoaded,
            this, &EmoteCache::onChannelEmotesLoaded);

    // Connect 7TV signals
    connect(m_7tvProvider, &SevenTVProvider::globalEmotesLoaded,
            this, &EmoteCache::onGlobalEmotesLoaded);
    connect(m_7tvProvider, &SevenTVProvider::channelEmotesLoaded,
            this, &EmoteCache::onChannelEmotesLoaded);
    connect(m_7tvProvider, &SevenTVProvider::emoteAdded,
            this, &EmoteCache::on7TVEmoteAdded);
    connect(m_7tvProvider, &SevenTVProvider::emoteRemoved,
            this, &EmoteCache::on7TVEmoteRemoved);

    // Connect FFZ signals
    connect(m_ffzProvider, &FFZProvider::globalEmotesLoaded,
            this, &EmoteCache::onGlobalEmotesLoaded);
    connect(m_ffzProvider, &FFZProvider::channelEmotesLoaded,
            this, &EmoteCache::onChannelEmotesLoaded);

    // Connect Twitch signals
    connect(m_twitchProvider, &TwitchEmoteProvider::globalEmotesLoaded,
            this, &EmoteCache::onGlobalEmotesLoaded);
    connect(m_twitchProvider, &TwitchEmoteProvider::channelEmotesLoaded,
            this, &EmoteCache::onChannelEmotesLoaded);

    connect(m_twitchProvider, &TwitchEmoteProvider::userEmotesLoaded,
            this, &EmoteCache::onUserEmotesLoaded);
    connect(m_twitchProvider, &TwitchEmoteProvider::userEmotesFailed,
            this, &EmoteCache::onUserEmotesFailed);

    // Connect Kick signals
    connect(m_kickSubscriptions, &KickSubscriptions::changed,
            this, &EmoteCache::onKickSubscriptionsChanged);
    connect(m_kickProvider, &KickEmoteProvider::userEmotesLoaded,
            this, &EmoteCache::onUserEmotesLoaded);
    connect(m_kickProvider, &KickEmoteProvider::userEmotesFailed,
            this, &EmoteCache::onUserEmotesFailed);
    connect(m_kickProvider, &KickEmoteProvider::globalEmotesLoaded,
            this, &EmoteCache::onGlobalEmotesLoaded);
    connect(m_kickProvider, &KickEmoteProvider::channelEmotesLoaded,
            this, &EmoteCache::onChannelEmotesLoaded);
}

void EmoteCache::loadGlobalEmotes()
{
    // If already fetching, don't start another fetch
    if (m_globalLoadPending > 0) {
        qCDebug(lcEmotes) << "[EmoteCache] loadGlobalEmotes: already pending";
        return;
    }

    // Try loading from disk cache first for instant availability
    bool hadCache = false;
    if (!m_globalLoaded) {
        hadCache = loadGlobalFromDisk();
        if (hadCache) {
            qCDebug(lcEmotes) << "[EmoteCache] loadGlobalEmotes: loaded" << m_globalEmotes.size() << "from disk cache";
            emit globalEmotesLoaded(); // Emit immediately so UI can use cached emotes
        }
    }

    // Always fetch from network to refresh cache (unless already loaded this session)
    if (m_globalLoaded && !hadCache) {
        qCDebug(lcEmotes) << "[EmoteCache] loadGlobalEmotes: already loaded from network";
        return;
    }

    qCDebug(lcEmotes) << "[EmoteCache] loadGlobalEmotes: starting fetch from BTTV, 7TV, FFZ, Twitch, Kick";
    m_globalLoadPending = 5; // BTTV, 7TV, FFZ, Twitch, Kick

    m_bttvProvider->fetchGlobalEmotes();
    m_7tvProvider->fetchGlobalEmotes();
    m_ffzProvider->fetchGlobalEmotes();
    m_twitchProvider->fetchGlobalEmotes();
    m_kickProvider->fetchGlobalEmotes();
}

void EmoteCache::loadChannelEmotes(const QString& channelId, PlatformType platform)
{
    if (const auto kept = m_keptChannels.find(channelId); kept != m_keptChannels.end()) kept->isOnlyKept = false;

    // If already fetching, don't start another fetch
    if (m_channelLoadPending.value(channelId, 0) > 0) {
        qCDebug(lcEmotes) << "[EmoteCache] loadChannelEmotes: already pending for" << channelId;
        return;
    }

    // Try loading from disk cache first for instant availability
    bool hadCache = false;
    if (!m_channelEmotes.contains(channelId)) {
        hadCache = loadChannelFromDisk(channelId);
        if (hadCache) {
            qCDebug(lcEmotes) << "[EmoteCache] loadChannelEmotes: loaded" << m_channelEmotes[channelId].size()
                              << "from disk cache for" << channelId;
            emit channelEmotesLoaded(channelId); // Emit immediately so UI can use cached emotes
        }
    }

    // If already loaded from network this session, don't re-fetch
    if (isChannelLoaded(channelId) && !hadCache) {
        qCDebug(lcEmotes) << "[EmoteCache] loadChannelEmotes: already loaded from network for" << channelId;
        return;
    }

    qCDebug(lcEmotes) << "[EmoteCache] loadChannelEmotes: starting fetch for channel" << channelId << "platform:" << platformDisplayName(platform);

    // Determine which providers to use based on platform
    int providersToLoad = 0;
    switch (platform) {
        case PlatformType::Twitch:
            // Twitch channels support: BTTV, 7TV, FFZ, Twitch
            providersToLoad = 4;
            m_bttvProvider->fetchChannelEmotes(channelId);
            m_7tvProvider->fetchChannelEmotes(channelId);
            m_ffzProvider->fetchChannelEmotes(channelId);
            m_twitchProvider->fetchChannelEmotes(channelId);
            m_7tvProvider->subscribeToChannel(channelId);
            break;

        case PlatformType::Kick:
            // Kick channels only support: Kick
            providersToLoad = 1;
            m_kickProvider->fetchChannelEmotes(channelId);
            break;

        case PlatformType::YouTube:
            // YouTube support would go here
            // For now, load generic emotes
            providersToLoad = 0;
            break;
    }

    m_channelLoadPending[channelId] = providersToLoad;
}

std::shared_ptr<void> EmoteCache::keepChannelEmotes(const QString& channelId, PlatformType platform)
{
    const auto kept = m_keptChannels.constFind(channelId);
    const bool isOnlyKept = kept != m_keptChannels.constEnd()
        ? kept->isOnlyKept : !m_channelEmotes.contains(channelId) && m_channelLoadPending.value(channelId) == 0;
    loadChannelEmotes(channelId, platform);
    KeptChannel& channel = m_keptChannels[channelId];
    ++channel.holders;
    channel.isOnlyKept = isOnlyKept;
    return {this, [cache = QPointer<EmoteCache>(this), channelId](void*) {
        if (cache) cache->releaseChannelEmotes(channelId);
    }};
}

void EmoteCache::releaseChannelEmotes(const QString& channelId)
{
    KeptChannel& channel = m_keptChannels[channelId];
    if (--channel.holders > 0) return;
    const bool isUnused = channel.isOnlyKept;
    m_keptChannels.remove(channelId);
    if (isUnused) unloadChannelEmotes(channelId);
}

void EmoteCache::unloadChannelEmotes(const QString& channelId)
{
    if (const auto kept = m_keptChannels.find(channelId); kept != m_keptChannels.end()) {
        kept->isOnlyKept = true;
        return;
    }
    QMutexLocker locker(&m_mutex);
    m_channelEmotes.remove(channelId);
    m_channelLoadPending.remove(channelId);

    m_7tvProvider->unsubscribeFromChannel(channelId);
}

Emote EmoteCache::findEmote(const QString& code, const QString& channelId, int accountId) const
{
    QMutexLocker locker(&m_mutex);

    // Check channel-specific emotes first
    if (!channelId.isEmpty() && m_channelEmotes.contains(channelId)) {
        const auto& channelMap = m_channelEmotes[channelId];
        if (channelMap.contains(code) && !isLocked(channelMap[code], channelId, accountId)) {
            Emote e = channelMap[code];
            if (e.provider() == EmoteProvider::SevenTV) {
                qCDebug(lcEmotes) << "[7TV:13] findEmote FOUND:" << code << "url:" << e.url1x().toString().left(50);
            }
            return e;
        }
    }

    for (const auto& section : m_accountEmotes.value(accountId).sections)
        for (const Emote& emote : section.emotes)
            if (emote.code() == code) return emote;

    // Check global emotes
    if (m_globalEmotes.contains(code)) {
        return m_globalEmotes[code];
    }

    return Emote();
}

QList<Emote> EmoteCache::findEmotes(const QString& text, const QString& channelId) const
{
    QList<Emote> found;
    QStringList words = text.split(' ', Qt::SkipEmptyParts);

    for (const QString& word : words) {
        Emote emote = findEmote(word, channelId);
        if (emote.isValid()) {
            found.append(emote);
        }
    }

    return found;
}

QList<Emote> EmoteCache::getAllEmotes(const QString& channelId) const
{
    QMutexLocker locker(&m_mutex);

    QList<Emote> emotes = m_globalEmotes.values();

    if (!channelId.isEmpty() && m_channelEmotes.contains(channelId)) {
        emotes.append(m_channelEmotes[channelId].values());
    }

    return emotes;
}

QList<Emote> EmoteCache::getGlobalEmotes() const
{
    QMutexLocker locker(&m_mutex);
    return m_globalEmotes.values();
}

QList<Emote> EmoteCache::getChannelEmotes(const QString& channelId) const
{
    QMutexLocker locker(&m_mutex);

    if (!channelId.isEmpty() && m_channelEmotes.contains(channelId)) {
        return m_channelEmotes[channelId].values();
    }

    return QList<Emote>();
}

QList<Emote> EmoteCache::searchEmotes(const QString& query, const QString& channelId, int limit,
                                      int accountId) const
{
    if (limit <= 0) return {};
    QMutexLocker locker(&m_mutex);

    QList<Emote> results;
    QString lowerQuery = query.toLower();

    // Search channel emotes first
    if (!channelId.isEmpty() && m_channelEmotes.contains(channelId)) {
        for (const Emote& emote : m_channelEmotes[channelId]) {
            if (emote.code().toLower().contains(lowerQuery) && !isLocked(emote, channelId, accountId)) {
                results.append(emote);
                if (results.size() >= limit) {
                    return results;
                }
            }
        }
    }

    for (const auto& section : m_accountEmotes.value(accountId).sections) {
        for (const Emote& emote : section.emotes) {
            if (!emote.code().contains(query, Qt::CaseInsensitive) || results.contains(emote)) continue;
            results.append(emote);
            if (results.size() >= limit) return results;
        }
    }

    // Search global emotes
    for (const Emote& emote : m_globalEmotes) {
        if (!results.contains(emote) && emote.code().toLower().contains(lowerQuery)) {
            results.append(emote);
            if (results.size() >= limit) {
                return results;
            }
        }
    }

    return results;
}

bool EmoteCache::isChannelLoaded(const QString& channelId) const
{
    QMutexLocker locker(&m_mutex);
    return m_channelEmotes.contains(channelId) && m_channelLoadPending.value(channelId, 0) == 0;
}

void EmoteCache::onGlobalEmotesLoaded(const QList<Emote>& emotes)
{
    qCDebug(lcEmotes) << "[EmoteCache] onGlobalEmotesLoaded: received" << emotes.size() << "emotes, pending:" << m_globalLoadPending;
    addEmotes(emotes);

    m_globalLoadPending--;
    if (m_globalLoadPending <= 0) {
        m_globalLoaded = true;
        qCDebug(lcEmotes) << "[EmoteCache] All global emotes loaded, total:" << m_globalEmotes.size();
        saveGlobalToDisk();
        emit globalEmotesLoaded();
    }
}

void EmoteCache::onChannelEmotesLoaded(const QString& channelId, const QList<Emote>& emotes)
{
    qCDebug(lcEmotes) << "[7TV:5] EmoteCache::onChannelEmotesLoaded received" << emotes.size() << "emotes for channelId:" << channelId;
    addEmotes(emotes, channelId);

    int pending = m_channelLoadPending.value(channelId, 0) - 1;
    m_channelLoadPending[channelId] = pending;

    qCDebug(lcEmotes) << "[7TV:6] Pending providers left:" << pending << "for channelId:" << channelId;

    if (pending <= 0) {
        qCDebug(lcEmotes) << "[7TV:7] All providers done, total emotes for channelId" << channelId << ":" << m_channelEmotes[channelId].size();
        saveChannelToDisk(channelId);
        qCDebug(lcEmotes) << "[7TV:8] Emitting channelEmotesLoaded signal";
        emit channelEmotesLoaded(channelId);
    }
}

void EmoteCache::on7TVEmoteAdded(const QString& channelId, const Emote& emote)
{
    {
        QMutexLocker locker(&m_mutex);
        if (channelId.isEmpty()) {
            m_globalEmotes.insert(emote.code(), emote);
        } else {
            m_channelEmotes[channelId].insert(emote.code(), emote);
        }
    }

    emit emoteAdded(channelId, emote);
}

void EmoteCache::on7TVEmoteRemoved(const QString& channelId, const QString& emoteId)
{
    QString code;
    {
        QMutexLocker locker(&m_mutex);

        // Find the emote code by ID
        if (channelId.isEmpty()) {
            for (auto it = m_globalEmotes.begin(); it != m_globalEmotes.end(); ++it) {
                if (it.value().provider() == EmoteProvider::SevenTV && it.value().id() == emoteId) {
                    code = it.key();
                    m_globalEmotes.erase(it);
                    break;
                }
            }
        } else if (m_channelEmotes.contains(channelId)) {
            auto& channelMap = m_channelEmotes[channelId];
            for (auto it = channelMap.begin(); it != channelMap.end(); ++it) {
                if (it.value().provider() == EmoteProvider::SevenTV && it.value().id() == emoteId) {
                    code = it.key();
                    channelMap.erase(it);
                    break;
                }
            }
        }
    }

    if (!code.isEmpty()) {
        emit emoteRemoved(channelId, emoteId);
    }
}

void EmoteCache::addEmotes(const QList<Emote>& emotes, const QString& channelId)
{
    QMutexLocker locker(&m_mutex);

    if (channelId.isEmpty()) {
        for (const Emote& emote : emotes) {
            m_globalEmotes.insert(emote.code(), emote);
        }
    } else {
        for (const Emote& emote : emotes) {
            m_channelEmotes[channelId].insert(emote.code(), emote);
        }
    }
}
