#include "chat_replay.h"
#include <algorithm>
#include "emotes/emote_cache.h"
#include "services/badge_cache.h"
#include "services/chat_tab_manager.h"
#include "translation/chat_translator.h"

namespace {

qint64 timeOf(const ChatMessage& message) { return message.timestamp().toMSecsSinceEpoch(); }

}  // namespace

ChatReplay::ChatReplay(const ConnectionKey& key, const QString& channelName, SourceFactory factory)
    : m_key(key)
    , m_channelName(channelName)
    , m_factory(std::move(factory))
    , m_session(VodSession::get(key.platform, key.vodId()))
    , m_sourceKind(SettingsManager::instance()->replaySource())
    , m_offset(SettingsManager::instance()->replayOffset(key.platform, channelName))
    , m_translations({1500, 40, 120})
{
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(RETRY_DELAY);
    connect(&m_retryTimer, &QTimer::timeout, this, [this] {
        if (!m_isFirstPage) update();
        else if (m_session->state() != VodSession::State::Closed) loadNext();
    });

    connect(m_session.get(), &VodSession::positionChanged, this, &ChatReplay::update);
    connect(m_session.get(), &VodSession::seeked, this, &ChatReplay::onSeeked);
    connect(m_session.get(), &VodSession::stateChanged, this, [this] {
        if (!m_source || (m_isFirstPage && !m_isLoading)) restart();
        emit statusChanged();
    });
    connect(m_session.get(), &VodSession::vodChanged, this, [this] {
        if (!m_source) restart();
        emit statusChanged();
    });

    auto* settings = SettingsManager::instance();
    connect(settings, &SettingsManager::chatTranslationToggled, this, &ChatReplay::translateRecent);
    connect(&m_translations, &TranslationQueue::translated, this, [this](const QString& id, const QString& text) {
        ChatTranslator::instance()->setError({});
        if (m_translated.size() >= KEPT_TRANSLATIONS) m_translated.clear();
        m_translated.insert(id, text);
        const auto message = std::find_if(m_messages.rbegin(), m_messages.rend(),
                                          [&](const ChatMessage& message) { return message.id() == id; });
        if (text.isEmpty() || message == m_messages.rend()) return;
        message->setTranslation(text);
        emit messageTranslated(id, text);
    });
    connect(&m_translations, &TranslationQueue::failed, this, [](const QStringList&, const QString& error) {
        ChatTranslator::instance()->setError(error);
    });

    const auto onChannelLoaded = [this](const QString& channel) {
        if (channel == m_key.channelId || channel.compare(m_channelName, Qt::CaseInsensitive) == 0) refreshParsed();
    };
    connect(EmoteCache::instance(), &EmoteCache::globalEmotesLoaded, this, &ChatReplay::refreshParsed);
    connect(EmoteCache::instance(), &EmoteCache::channelEmotesLoaded, this, onChannelLoaded);
    connect(BadgeCache::instance(), &BadgeCache::globalBadgesLoaded, this, &ChatReplay::refreshParsed);
    connect(BadgeCache::instance(), &BadgeCache::channelBadgesLoaded, this, onChannelLoaded);
}

void ChatReplay::start()
{
    if (m_isStarted) return;
    m_isStarted = true;
    m_session->load();
    restart();
}

QString ChatReplay::status() const
{
    if (m_session->state() == VodSession::State::Closed)
        return "Disconnected from the VOD – play it again to continue the chat";
    if (!m_session->error().isEmpty() && !m_session->vod().start.isValid()) return m_session->error();
    return m_error;
}

void ChatReplay::setSource(ReplaySource source)
{
    if (m_sourceKind == source) return;
    m_sourceKind = source;
    SettingsManager::instance()->setReplaySource(source);
    restart();
}

void ChatReplay::setOffset(double seconds)
{
    if (m_offset == seconds) return;
    m_offset = seconds;
    SettingsManager::instance()->setReplayOffset(m_key.platform, m_channelName, seconds);
    onSeeked();
}

qint64 ChatReplay::chatTime() const
{
    return m_session->vod().start.toMSecsSinceEpoch() + qint64(1000 * (m_session->position() - m_offset));
}

void ChatReplay::onSeeked()
{
    m_translations.clear();
    const qint64 now = chatTime();
    if (!m_source || m_isFirstPage || now < m_loadedFrom || now > m_loadedUntil) return restart();

    // Messages that come later now are taken back
    bool isRewound = false;
    for (; !m_messages.isEmpty() && timeOf(m_messages.last()) > now; isRewound = true)
        m_upcoming.push_front(m_messages.takeLast());
    if (isRewound) emit messagesReset();
    update();
}

void ChatReplay::restart()
{
    m_retryTimer.stop();
    m_source.reset();
    m_isLoading = false;
    m_isFirstPage = true;
    m_isComplete = false;
    m_translations.clear();
    m_upcoming.clear();
    m_known.clear();
    if (!m_messages.isEmpty()) {
        m_messages.clear();
        emit messagesReset();
    }
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit statusChanged();
    }
    // Without a player there is nothing to follow
    const Vod& vod = m_session->vod();
    if (!m_isStarted || !vod.start.isValid() || m_session->state() == VodSession::State::Closed) return;

    if (m_factory) m_source = m_factory(m_sourceKind, vod);
    else if (m_sourceKind == ReplaySource::LocalLogs) m_source = ChatReplaySource::localLogs(vod, m_channelName);
    else m_source = ChatReplaySource::platform(vod);
    m_loadedFrom = m_loadedUntil = chatTime();
    loadNext();
}

void ChatReplay::loadNext()
{
    if (!m_source || m_isLoading || m_isComplete) return;
    m_isLoading = true;
    m_source->load(m_loadedUntil, m_isFirstPage, [this](const ReplayPage& page) { onPage(page); });
}

void ChatReplay::onPage(const ReplayPage& page)
{
    m_isLoading = false;
    if (m_error != page.error) {
        m_error = page.error;
        emit statusChanged();
    }
    if (!page.error.isEmpty()) return m_retryTimer.start();

    for (const ChatMessage& message : page.messages) {
        if (m_known.contains(message.id())) continue;
        m_known.insert(message.id());
        m_upcoming.push_back(message);
    }
    std::stable_sort(m_upcoming.begin(), m_upcoming.end(),
                     [](const ChatMessage& a, const ChatMessage& b) { return a.timestamp() < b.timestamp(); });
    m_loadedUntil = qMax(m_loadedUntil, page.next);
    if (page.isEnd && m_session->vod().isRunning) m_retryTimer.start();
    else m_isComplete = page.isEnd;

    if (m_isFirstPage) {
        // The messages from before are shown together
        m_isFirstPage = false;
        if (!m_upcoming.empty()) m_loadedFrom = qMin(m_loadedFrom, timeOf(m_upcoming.front()));
        while (!m_upcoming.empty() && timeOf(m_upcoming.front()) <= chatTime()) {
            ChatMessage message = m_upcoming.front();
            m_upcoming.pop_front();
            ChatTabManager::parseMessageEmotes(message, m_key);
            message.setTranslation(m_translated.value(message.id()));
            m_messages.append(message);
        }
        limitMessages();
        emit messagesReset();
        translateRecent();
    }
    update();
}

void ChatReplay::update()
{
    if (!m_source || m_isFirstPage) return;
    const qint64 now = chatTime();
    while (!m_upcoming.empty() && timeOf(m_upcoming.front()) <= now) {
        const ChatMessage message = m_upcoming.front();
        m_upcoming.pop_front();
        show(message);
    }
    if (m_loadedUntil < now + AHEAD && !m_retryTimer.isActive()) loadNext();
}

void ChatReplay::show(ChatMessage message)
{
    ChatTabManager::parseMessageEmotes(message, m_key);
    message.setTranslation(m_translated.value(message.id()));
    m_messages.append(message);
    limitMessages();
    emit messageAdded(message);
    if (SettingsManager::instance()->translatesChat(m_key.platform, m_channelName)) translate(message);
}

void ChatReplay::limitMessages()
{
    const qsizetype excess = m_messages.size() - qMax(1, SettingsManager::instance()->messageHistoryLimit());
    if (excess <= 0) return;
    m_messages.remove(0, excess);
    m_loadedFrom = qMax(m_loadedFrom, timeOf(m_messages.first()));
    if (m_known.size() < KEPT_IDS) return;
    m_known.clear();
    for (const ChatMessage& message : std::as_const(m_messages)) m_known.insert(message.id());
    for (const ChatMessage& message : m_upcoming) m_known.insert(message.id());
}

void ChatReplay::translate(const ChatMessage& message)
{
    if (m_translated.contains(message.id())) return;
    const QString text = ChatTranslator::translatableText(message);
    if (!text.isEmpty()) m_translations.add(message.id(), text);
}

void ChatReplay::translateRecent()
{
    m_translations.clear();
    if (!SettingsManager::instance()->translatesChat(m_key.platform, m_channelName)) return;
    for (qsizetype i = qMax<qsizetype>(0, m_messages.size() - TRANSLATED_AT_ONCE); i < m_messages.size(); ++i)
        translate(m_messages[i]);
}

// With emotes and badges that arrived since
void ChatReplay::refreshParsed()
{
    if (m_messages.isEmpty() && m_upcoming.empty()) return;
    const auto refreshBadges = [this](ChatMessage& message) {
        if (m_key.platform != PlatformType::Twitch) return;
        ChatUser user = message.user();
        QList<UserBadge> badges = user.badges();
        for (UserBadge& badge : badges)
            badge.imageUrl = BadgeCache::instance()->getBadgeUrl(badge.id, m_channelName.toLower());
        user.setBadges(badges);
        message.setUser(user);
    };
    for (ChatMessage& message : m_upcoming) refreshBadges(message);
    for (ChatMessage& message : m_messages) {
        refreshBadges(message);
        ChatTabManager::parseMessageEmotes(message, m_key);
    }
    emit messagesReset();
}

ChatReplays* ChatReplays::s_instance = nullptr;

ChatReplays* ChatReplays::instance()
{
    if (!s_instance) s_instance = new ChatReplays();
    return s_instance;
}

void ChatReplays::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

void ChatReplays::subscribe(int subscriber, const ConnectionKey& key, const QString& channelName)
{
    Entry& entry = m_replays[key];
    if (!entry.replay) entry.replay = std::make_shared<ChatReplay>(key, channelName);
    entry.subscribers.insert(subscriber);
}

void ChatReplays::unsubscribe(int subscriber, const ConnectionKey& key)
{
    const auto entry = m_replays.find(key);
    if (entry == m_replays.end()) return;
    entry->subscribers.remove(subscriber);
    if (entry->subscribers.isEmpty()) m_replays.erase(entry);
}

ChatReplay* ChatReplays::replay(const ConnectionKey& key) const
{
    return m_replays.value(key).replay.get();
}
