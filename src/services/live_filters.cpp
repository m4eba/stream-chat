#include "live_filters.h"
#include "chat_connection_manager.h"
#include "message_fragments.h"
#include "settings_manager.h"
#include <QTimer>
#include <algorithm>
#include <tuple>

namespace {

constexpr int OWN_MESSAGE_DELAY_SECONDS = 10;

// A channel that is open with two accounts delivers every message twice. What one account wrote
// has a made-up ID in its own chat, see ChatTabManager::echoOwnMessage().
bool isSameMessage(const LiveFilters::Match& a, const LiveFilters::Match& b)
{
    if (a.chat == b.chat || a.chat.platform != b.chat.platform || a.chat.channelId != b.chat.channelId) return false;
    if (a.message.id() == b.message.id()) return true;
    return a.message.isSentFromHere() != b.message.isSentFromHere() &&
           a.message.user().id() == b.message.user().id() &&
           a.message.rawContent() == b.message.rawContent() &&
           qAbs(a.message.timestamp().secsTo(b.message.timestamp())) < OWN_MESSAGE_DELAY_SECONDS;
}

} // namespace

LiveFilters* LiveFilters::instance()
{
    static auto* instance = new LiveFilters();
    return instance;
}

NamedChannel LiveFilters::channel(const ConnectionKey& chat)
{
    const auto* connection = ChatConnectionManager::instance()->getConnection(chat);
    return {chat.platform, connection ? connection->channelName.toLower() : QString()};
}

QList<NamedChannel> LiveFilters::openChannels()
{
    QList<NamedChannel> channels;
    for (const auto& chat : chats({}))
        if (const auto open = channel(chat); !channels.contains(open)) channels.append(open);
    std::sort(channels.begin(), channels.end(), [](const NamedChannel& a, const NamedChannel& b) {
        return std::tie(a.name, a.platform) < std::tie(b.name, b.platform);
    });
    return channels;
}

QList<ConnectionKey> LiveFilters::chats(const MessageQuery& query)
{
    auto keys = ChatConnectionManager::instance()->allConnectionKeys();
    keys.removeIf([&](const ConnectionKey& key) { return !query.includesChannel(channel(key)); });
    return keys;
}

bool LiveFilters::Filter::accepts(const ConnectionKey& chat, const ChatMessage& message) const
{
    if (!query.includesChannel(channel(chat)) || !matcher.matches(message)) return false;
    const auto keys = ChatConnectionManager::instance()->allConnectionKeys();
    const bool isOpenTwice = std::any_of(keys.begin(), keys.end(), [&](const ConnectionKey& key) {
        return key != chat && key.platform == chat.platform && key.channelId == chat.channelId;
    });
    return !isOpenTwice || std::none_of(matches.begin(), matches.end(), [&](const Match& match) {
               return isSameMessage(match, {chat, channel(chat), message});
           });
}

bool LiveFilters::Filter::add(const ConnectionKey& chat, const QList<ChatMessage>& messages)
{
    if (messages.isEmpty() || !query.includesChannel(channel(chat))) return false;
    since = qMin(since, messages.first().timestamp());
    for (ChatMessage message : messages) {
        if (!accepts(chat, message)) continue;
        message.setRestored(ChatMessage::Restored::No);  // The divider is only for the chat itself
        matches.append({chat, channel(chat), message});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Match& a, const Match& b) {
        return a.message.timestamp() < b.message.timestamp();
    });
    trim();
    return true;
}

void LiveFilters::Filter::trim()
{
    const int limit = qMax(1, SettingsManager::instance()->messageHistoryLimit());
    if (matches.size() > limit) matches.remove(0, matches.size() - limit);
}

LiveFilters::Filter LiveFilters::start(const MessageQuery& query)
{
    Filter filter(query);
    filter.since = QDateTime::currentDateTime();
    for (const auto& chat : chats(query)) filter.add(chat, ChatConnectionManager::instance()->messages(chat));
    return filter;
}

void LiveFilters::subscribe(int subscriberId, const ConnectionKey& filter)
{
    auto it = m_filters.find(filter);
    if (it == m_filters.end()) it = m_filters.insert(filter, start(MessageQuery::fromKey(filter)));
    it->subscribers.insert(subscriberId);
}

void LiveFilters::unsubscribe(int subscriberId, const ConnectionKey& filter)
{
    const auto it = m_filters.find(filter);
    if (it == m_filters.end()) return;
    it->subscribers.remove(subscriberId);
    // Panes are rebuilt when they move, so the next subscriber may come in the same step
    QTimer::singleShot(0, this, [this, filter]() {
        const auto it = m_filters.constFind(filter);
        if (it != m_filters.constEnd() && it->subscribers.isEmpty()) m_filters.erase(it);
    });
}

QList<LiveFilters::Match> LiveFilters::matches(const ConnectionKey& filter) const
{
    const auto it = m_filters.constFind(filter);
    return it == m_filters.constEnd() ? QList<Match>() : it->matches;
}

QDateTime LiveFilters::since(const ConnectionKey& filter) const
{
    const auto it = m_filters.constFind(filter);
    return it == m_filters.constEnd() ? QDateTime() : it->since;
}

void LiveFilters::addMessage(const ConnectionKey& chat, const ChatMessage& message)
{
    for (auto it = m_filters.begin(); it != m_filters.end(); ++it) {
        if (!it->accepts(chat, message)) continue;
        it->matches.append({chat, channel(chat), message});
        it->trim();
        emit matched(it.key(), {chat, channel(chat), message});
    }
}

void LiveFilters::addRestoredMessages(const ConnectionKey& chat)
{
    auto messages = ChatConnectionManager::instance()->messages(chat);
    messages.removeIf([](const ChatMessage& message) { return !message.isRestored(); });
    for (auto it = m_filters.begin(); it != m_filters.end(); ++it)
        if (it->add(chat, messages)) emit changed(it.key());
}

void LiveFilters::applyEvent(const ConnectionKey& chat, const ChatEventPtr& event)
{
    const auto* deleted = dynamic_cast<const MessageDeletedEvent*>(event.data());
    if (!deleted && event->type() != ChatEventType::ChatCleared) return;
    for (auto it = m_filters.begin(); it != m_filters.end(); ++it) {
        bool isChanged = false;
        if (deleted) {
            for (Match& match : it->matches) {
                if (match.chat.platform != chat.platform || match.message.id() != deleted->messageId()) continue;
                match.message.setDeleted(true);
                isChanged = true;
            }
        } else {
            isChanged = it->matches.removeIf([&](const Match& match) { return match.chat == chat; }) > 0;
        }
        if (isChanged) emit changed(it.key());
    }
}

void LiveFilters::reparseMessages(const ConnectionKey& chat)
{
    for (auto it = m_filters.begin(); it != m_filters.end(); ++it) {
        bool isChanged = false;
        for (Match& match : it->matches) {
            if (match.chat != chat) continue;
            match.message.setFragments(parseLiveFragments(match.message, chat));
            isChanged = true;
        }
        if (isChanged) emit changed(it.key());
    }
}
