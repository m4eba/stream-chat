#include "live_filters.h"
#include "chat_connection_manager.h"
#include "message_fragments.h"
#include "settings_manager.h"
#include <algorithm>
#include <tuple>

namespace {

constexpr int OWN_MESSAGE_DELAY_SECONDS = 10;

// A channel that is open with two accounts delivers every message twice, and a chat that is opened
// again restores messages from the log. Their IDs differ if one of them was written here, see
// ChatTabManager::echoOwnMessage(), or comes from the plain log.
bool isSameMessage(const LiveFilter::Match& known, const LiveFilter::Match& added)
{
    if (known.chat.platform != added.chat.platform || known.chat.channelId != added.chat.channelId) return false;
    if (known.message.id() == added.message.id()) return true;
    const bool isOneSentFromHere = known.message.isSentFromHere() != added.message.isSentFromHere();
    if (!isOneSentFromHere && !added.message.isRestored()) return false;
    const auto oneLine = [](QString text) { return text.replace('\n', ' ').replace('\r', ' '); };
    // What was written here has no user ID, only the name
    return qAbs(known.message.timestamp().toSecsSinceEpoch() - added.message.timestamp().toSecsSinceEpoch()) <
               (isOneSentFromHere ? OWN_MESSAGE_DELAY_SECONDS : 1) &&
           known.message.user().shownName() == added.message.user().shownName() &&
           oneLine(known.message.rawContent()) == oneLine(added.message.rawContent());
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

LiveFilter::LiveFilter(const MessageQuery& query)
    : m_query(query)
    , m_matcher(query)
    , m_since(QDateTime::currentDateTime())
{
    for (const auto& chat : LiveFilters::chats(query)) add(chat, ChatConnectionManager::instance()->messages(chat));
}

bool LiveFilter::accepts(const ConnectionKey& chat, const ChatMessage& message) const
{
    const auto channel = LiveFilters::channel(chat);
    if (!m_query.includesChannel(channel) || !m_matcher.matches(message)) return false;
    const auto keys = ChatConnectionManager::instance()->allConnectionKeys();
    const bool isOpenTwice = std::any_of(keys.begin(), keys.end(), [&](const ConnectionKey& key) {
        return key != chat && key.platform == chat.platform && key.channelId == chat.channelId;
    });
    const bool mayBeKnown = isOpenTwice || message.isRestored();
    return !mayBeKnown || std::none_of(m_matches.begin(), m_matches.end(), [&](const Match& match) {
               return isSameMessage(match, {chat, channel, message});
           });
}

bool LiveFilter::add(const ConnectionKey& chat, const QList<ChatMessage>& messages)
{
    const auto channel = LiveFilters::channel(chat);
    if (messages.isEmpty() || !m_query.includesChannel(channel)) return false;
    m_since = qMin(m_since, messages.first().timestamp());
    for (ChatMessage message : messages) {
        if (!accepts(chat, message)) continue;
        message.setRestored(ChatMessage::Restored::No);  // The divider is only for the chat itself
        m_matches.append({chat, channel, message});
    }
    std::stable_sort(m_matches.begin(), m_matches.end(), [](const Match& a, const Match& b) {
        return a.message.timestamp() < b.message.timestamp();
    });
    trim();
    return true;
}

void LiveFilter::trim()
{
    const int limit = qMax(1, SettingsManager::instance()->messageHistoryLimit());
    if (m_matches.size() <= limit) return;
    m_matches.remove(0, m_matches.size() - limit);
    m_since = qMax(m_since, m_matches.first().message.timestamp());
}

void LiveFilter::addMessage(const ConnectionKey& chat, const ChatMessage& message)
{
    if (!accepts(chat, message)) return;
    const Match match{chat, LiveFilters::channel(chat), message};
    m_matches.append(match);
    trim();
    emit matched(match);
}

void LiveFilter::addRestoredMessages(const ConnectionKey& chat, const QList<ChatMessage>& messages)
{
    if (add(chat, messages)) emit changed();
}

void LiveFilter::applyEvent(const ConnectionKey& chat, const ChatEventPtr& event)
{
    bool isChanged = false;
    if (const auto* deleted = dynamic_cast<const MessageDeletedEvent*>(event.data())) {
        for (Match& match : m_matches) {
            if (match.chat.platform != chat.platform || match.message.id() != deleted->messageId()) continue;
            match.message.setDeleted(true);
            isChanged = true;
        }
    } else if (event->type() == ChatEventType::ChatCleared) {
        isChanged = m_matches.removeIf([&](const Match& match) { return match.chat == chat; }) > 0;
    }
    if (isChanged) emit changed();
}

void LiveFilter::reparseMessages(const ConnectionKey& chat)
{
    bool isChanged = false;
    for (Match& match : m_matches) {
        if (match.chat != chat) continue;
        match.message.setFragments(parseLiveFragments(match.message, chat));
        isChanged = true;
    }
    if (isChanged) emit changed();
}

void LiveFilter::setTranslation(const ConnectionKey& chat, const QString& messageId, const QString& translation)
{
    for (Match& match : m_matches) {
        if (match.chat.platform != chat.platform || match.message.id() != messageId) continue;
        match.message.setTranslation(translation);
        emit translated(messageId, translation);
        return;
    }
    // It may only match now
    const auto messages = ChatConnectionManager::instance()->messages(chat);
    const auto message = std::find_if(messages.rbegin(), messages.rend(), [&](const ChatMessage& candidate) {
        return candidate.id() == messageId;
    });
    if (message == messages.rend() || message->timestamp() < m_since || !accepts(chat, *message)) return;
    add(chat, {*message});
    emit changed();
}

std::shared_ptr<LiveFilter> LiveFilters::get(const QString& input)
{
    auto filter = m_filters.value(input).lock();
    if (!filter) m_filters[input] = filter = std::make_shared<LiveFilter>(MessageQuery(input, MessageQuery::Kind::Filter));
    return filter;
}

QList<std::shared_ptr<LiveFilter>> LiveFilters::inUse()
{
    QList<std::shared_ptr<LiveFilter>> filters;
    for (auto it = m_filters.begin(); it != m_filters.end();) {
        if (auto filter = it->lock()) {
            filters.append(filter);
            ++it;
        } else {
            it = m_filters.erase(it);
        }
    }
    return filters;
}

void LiveFilters::addMessage(const ConnectionKey& chat, const ChatMessage& message)
{
    for (const auto& filter : inUse()) filter->addMessage(chat, message);
}

void LiveFilters::addRestoredMessages(const ConnectionKey& chat)
{
    auto messages = ChatConnectionManager::instance()->messages(chat);
    messages.removeIf([](const ChatMessage& message) { return !message.isRestored(); });
    for (const auto& filter : inUse()) filter->addRestoredMessages(chat, messages);
}

void LiveFilters::applyEvent(const ConnectionKey& chat, const ChatEventPtr& event)
{
    for (const auto& filter : inUse()) filter->applyEvent(chat, event);
}

void LiveFilters::reparseMessages(const ConnectionKey& chat)
{
    for (const auto& filter : inUse()) filter->reparseMessages(chat);
}

void LiveFilters::setTranslation(const ConnectionKey& chat, const QString& messageId, const QString& translation)
{
    for (const auto& filter : inUse()) filter->setTranslation(chat, messageId, translation);
}
