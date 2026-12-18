#include "chat_message_model.h"
#include "services/badge_cache.h"
#include "services/chat_tab_manager.h"
#include "services/message_history.h"
#include "services/settings_manager.h"
#include "core/models/chat_message.h"

ChatMessageModel::ChatMessageModel(QObject* parent)
    : QAbstractListModel(parent)
{
    auto* tabManager = ChatTabManager::instance();
    connect(tabManager, &ChatTabManager::messageReceived, this, &ChatMessageModel::onMessageReceived);
    connect(tabManager, &ChatTabManager::connectionStateChanged, this, &ChatMessageModel::onConnectionStateChanged);
    connect(tabManager, &ChatTabManager::messagesUpdated, this, &ChatMessageModel::onMessagesUpdated);
    connect(tabManager, &ChatTabManager::eventReceived, this, &ChatMessageModel::onEventReceived);
    connect(BadgeCache::instance(), &BadgeCache::globalBadgesLoaded, this, &ChatMessageModel::onBadgesLoaded);
    connect(BadgeCache::instance(), &BadgeCache::channelBadgesLoaded, this, &ChatMessageModel::onBadgesLoaded);
}

ChatMessageModel::ChatMessageModel(const ConnectionKey& key, QObject* parent)
    : ChatMessageModel(parent)
{
    m_connectionKey = key;

    // Get initial state
    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    if (conn) {
        m_state = conn->state;
        m_messages = conn->messages;
    }
}

int ChatMessageModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;

    return m_messages.size();
}

QVariant ChatMessageModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.model() != this || index.row() >= m_messages.size()) return {};

    const ChatMessage& msg = m_messages.at(index.row());
    const ChatUser& user = msg.user();

    switch (role) {
    case IdRole:
        return msg.id();
    case UserIdRole:
        return user.id();
    case UsernameRole:
        return user.username();
    case DisplayNameRole:
        return user.displayName();
    case MessageRole:
        return msg.rawContent();
    case TimestampRole:
        return msg.timestamp();
    case UsernameColorRole:
        return user.color().name();
    case IsActionRole:
        return msg.messageType() == MessageType::Action;
    case IsFirstMessageRole:
        return msg.isFirstMessage();
    case IsReturningChatterRole:
        return false; // Not tracked in current model
    case IsDeletedRole:
        return msg.isDeleted();
    case BadgesRole: {
        QVariantList badges;
        for (const auto& badge : user.badges()) {
            QVariantMap map;
            map["id"] = badge.id;
            map["name"] = badge.name;
            map["url"] = badge.imageUrl.toString();
            badges.append(map);
        }
        return badges;
    }
    case EmotesRole: {
        QVariantList emotes;
        int pos = 0;
        for (const auto& fragment : msg.fragments()) {
            if (fragment.type == FragmentType::Emote) {
                QVariantMap map;
                map["id"] = fragment.emote.id();
                map["code"] = fragment.emote.code();
                map["url"] = fragment.emote.bestUrl().toString();
                map["start"] = pos;
                map["end"] = pos + fragment.text.length();
                emotes.append(map);
            }
            pos += fragment.text.length();
        }
        return emotes;
    }
    case ElementsRole:
        return parseMessageElements(msg);
    case TimeHeaderRole:
        return timeHeader(index.row());
    case ChatMessageRole:
        return QVariant::fromValue(withBadgeImages(msg));
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> ChatMessageModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[IdRole] = "messageId";
    roles[UserIdRole] = "userId";
    roles[UsernameRole] = "username";
    roles[DisplayNameRole] = "displayName";
    roles[MessageRole] = "messageText";
    roles[TimestampRole] = "timestamp";
    roles[UsernameColorRole] = "usernameColor";
    roles[IsActionRole] = "isAction";
    roles[IsFirstMessageRole] = "isFirstMessage";
    roles[IsReturningChatterRole] = "isReturningChatter";
    roles[IsDeletedRole] = "isDeleted";
    roles[BadgesRole] = "badges";
    roles[EmotesRole] = "emotes";
    roles[ElementsRole] = "elements";
    roles[TimeHeaderRole] = "timeHeader";
    roles[ChatMessageRole] = "chatMessage";
    return roles;
}

QString ChatMessageModel::connectionState() const
{
    switch (m_state) {
    case ConnectionState::Disconnected: return "disconnected";
    case ConnectionState::Connecting: return "connecting";
    case ConnectionState::Connected: return "connected";
    case ConnectionState::Reconnecting: return "reconnecting";
    case ConnectionState::Error: return "error";
    default: return "unknown";
    }
}

QString ChatMessageModel::connectionKey() const
{
    return m_connectionKey.toString();
}

void ChatMessageModel::setConnectionKey(const QString& key)
{
    ConnectionKey newKey = ConnectionKey::fromString(key);
    if (newKey == m_connectionKey) return;

    beginResetModel();
    m_connectionKey = newKey;
    m_historyCount = 0;

    // Get initial state and count
    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    if (conn) {
        m_state = conn->state;
        m_messages = conn->messages;
    } else {
        m_state = ConnectionState::Disconnected;
        m_messages.clear();
    }

    endResetModel();

    setNewWhilePaused(0);
    // After a restart, go on where the chat ended
    if (m_messages.size() < HISTORY_PAGE) loadMoreHistory();
    emit connectionKeyChanged();
    emit countChanged();
    emit connectionStateChanged();
}

int ChatMessageModel::loadMoreHistory()
{
    const qsizetype room = MAX_PAUSED_BACKLOG - (m_messages.size() - connectionMessages().size());
    const QString oldest = m_messages.isEmpty() ? QString() : m_messages.first().id();
    QList<ChatMessage> older = MessageHistory::instance()->messagesBefore(
        m_connectionKey, oldest, int(qMin<qsizetype>(room, HISTORY_PAGE)));
    if (older.isEmpty()) return 0;
    for (auto& message : older)
        ChatTabManager::instance()->parseMessageEmotes(message, m_connectionKey.channelId);

    beginInsertRows({}, 0, older.size() - 1);
    m_messages = older + m_messages;
    m_historyCount += older.size();
    endInsertRows();
    if (older.size() < m_messages.size()) {
        const auto next = index(older.size());
        emit dataChanged(next, next, {TimeHeaderRole});
    }
    emit countChanged();
    return older.size();
}

QString ChatMessageModel::timeHeader(int row) const
{
    if (row == 0 && m_historyCount == 0) return {};
    const QDateTime time = m_messages.at(row).timestamp();
    if (row > 0 && m_messages.at(row - 1).timestamp().secsTo(time) < TIME_HEADER_GAP_SECS) return {};
    const QLocale locale;
    const QString clock = locale.toString(time.time(), QLocale::ShortFormat);
    return time.date() == QDate::currentDate() ? clock
        : locale.toString(time.date(), QLocale::ShortFormat) + " " + clock;
}

void ChatMessageModel::setPaused(bool paused)
{
    if (paused == m_paused) return;

    m_paused = paused;
    if (!m_paused) {
        trimHistory();
        setNewWhilePaused(0);
    }
    emit pausedChanged();
}

void ChatMessageModel::setNewWhilePaused(int count)
{
    if (count == m_newWhilePaused) return;

    m_newWhilePaused = count;
    emit newWhilePausedChanged();
}

const QList<ChatMessage>& ChatMessageModel::connectionMessages() const
{
    return ChatConnectionManager::instance()->messages(m_connectionKey);
}

// Takes over new messages row by row. A model reset would lose the scroll position.
void ChatMessageModel::syncMessages()
{
    const QList<ChatMessage>& messages = connectionMessages();

    qsizetype known = -1;
    if (m_messages.size() > m_historyCount) {
        const QString lastId = m_messages.last().id();
        known = messages.size() - 1;
        while (known >= 0 && messages[known].id() != lastId) known--;
    }

    if (known < 0 && m_messages.size() > m_historyCount) {
        // Nothing in common, e.g. the chat was cleared
        beginResetModel();
        m_messages = messages;
        m_historyCount = 0;
        endResetModel();
    } else if (known + 1 < messages.size()) {
        const QList<ChatMessage> added = messages.mid(known + 1);
        beginInsertRows({}, m_messages.size(), m_messages.size() + added.size() - 1);
        m_messages.append(added);
        endInsertRows();
    }

    trimHistory();
}

void ChatMessageModel::trimHistory()
{
    const qsizetype limit = qMax(1, SettingsManager::instance()->messageHistoryLimit())
                          + (m_paused ? MAX_PAUSED_BACKLOG : 0);
    const qsizetype excess = m_messages.size() - limit;
    if (excess <= 0) return;

    beginRemoveRows({}, 0, excess - 1);
    m_messages.remove(0, excess);
    m_historyCount = qMax<qsizetype>(0, m_historyCount - excess);
    endRemoveRows();
    emit countChanged();
}

void ChatMessageModel::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    if (key != m_connectionKey) return;
    Q_UNUSED(message)

    syncMessages();
    if (m_paused) {
        setNewWhilePaused(m_newWhilePaused + 1);
    }
    emit countChanged();
    emit newMessageReceived();
}

// Messages can arrive, and be stored, before the badge list is there
ChatMessage ChatMessageModel::withBadgeImages(ChatMessage message) const
{
    ChatUser user = message.user();
    QList<UserBadge> badges = user.badges();
    const auto* connection = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    const QString channel = connection ? connection->channelName.toLower() : QString();
    for (auto& badge : badges) {
        if (badge.imageUrl.isEmpty()) badge.imageUrl = BadgeCache::instance()->getBadgeUrl(badge.id, channel);
    }
    user.setBadges(badges);
    message.setUser(user);
    return message;
}

void ChatMessageModel::onBadgesLoaded()
{
    if (!m_messages.isEmpty()) emit dataChanged(index(0), index(m_messages.size() - 1), {ChatMessageRole});
}

void ChatMessageModel::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    if (key != m_connectionKey) return;

    m_state = state;
    emit connectionStateChanged();
}

void ChatMessageModel::onMessagesUpdated(const ConnectionKey& key)
{
    if (key != m_connectionKey) return;

    syncMessages();

    for (qsizetype row = 0; row < m_historyCount; ++row)
        ChatTabManager::instance()->parseMessageEmotes(m_messages[row], m_connectionKey.channelId);

    // Same messages with new content (emotes). The connection holds the newest
    // part of our rows, older ones were kept while paused.
    const QList<ChatMessage>& messages = connectionMessages();
    const qsizetype first = m_messages.size() - messages.size();
    if (!messages.isEmpty() && first >= 0) {
        std::copy(messages.begin(), messages.end(), m_messages.begin() + first);
    }
    if (!m_messages.isEmpty()) emit dataChanged(index(0), index(m_messages.size() - 1));
    emit countChanged();
}

template <typename Predicate>
void ChatMessageModel::markDeleted(Predicate matches)
{
    for (qsizetype row = 0; row < m_messages.size(); ++row) {
        if (m_messages.at(row).isDeleted() || !matches(m_messages.at(row))) continue;
        m_messages[row].setDeleted(true);
        emit dataChanged(index(row), index(row), {IsDeletedRole, ChatMessageRole});
    }
}

void ChatMessageModel::onEventReceived(const ConnectionKey& key, const ChatEventPtr& event)
{
    if (key != m_connectionKey) return;

    QString userId;
    if (auto* deleted = dynamic_cast<MessageDeletedEvent*>(event.data())) {
        markDeleted([id = deleted->messageId()](const ChatMessage& msg) { return msg.id() == id; });
    } else if (auto* timeout = dynamic_cast<TimeoutEvent*>(event.data())) {
        userId = timeout->userId();
    } else if (auto* ban = dynamic_cast<BanEvent*>(event.data())) {
        userId = ban->userId();
    }
    if (userId.isEmpty()) return;
    // A timeout or ban removes everything the user wrote
    ChatConnectionManager::instance()->markUserMessagesDeleted(key, userId);
    markDeleted([&userId](const ChatMessage& msg) { return msg.user().id() == userId; });
}

QVariantList ChatMessageModel::parseMessageElements(const ChatMessage& msg) const
{
    QVariantList elements;

    for (const auto& fragment : msg.fragments()) {
        QVariantMap elem;
        switch (fragment.type) {
        case FragmentType::Text:
            elem["type"] = "text";
            elem["text"] = fragment.text;
            break;
        case FragmentType::Emote:
            elem["type"] = "emote";
            elem["id"] = fragment.emote.id();
            elem["code"] = fragment.emote.code();
            elem["url"] = fragment.emote.bestUrl().toString();
            break;
        case FragmentType::Mention:
            elem["type"] = "mention";
            elem["text"] = fragment.text;
            elem["userId"] = fragment.userId;
            break;
        case FragmentType::Link:
            elem["type"] = "link";
            elem["text"] = fragment.text;
            elem["url"] = fragment.url;
            break;
        }
        elements.append(elem);
    }

    return elements;
}
