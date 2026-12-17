#include "chat_message_model.h"
#include "services/chat_tab_manager.h"
#include "core/models/chat_message.h"

ChatMessageModel::ChatMessageModel(QObject* parent)
    : QAbstractListModel(parent)
{
    auto* tabManager = ChatTabManager::instance();
    connect(tabManager, &ChatTabManager::messageReceived, this, &ChatMessageModel::onMessageReceived);
    connect(tabManager, &ChatTabManager::connectionStateChanged, this, &ChatMessageModel::onConnectionStateChanged);
    connect(tabManager, &ChatTabManager::messagesUpdated, this, &ChatMessageModel::onMessagesUpdated);
}

ChatMessageModel::ChatMessageModel(const ConnectionKey& key, QObject* parent)
    : QAbstractListModel(parent)
    , m_connectionKey(key)
{
    auto* tabManager = ChatTabManager::instance();

    connect(tabManager, &ChatTabManager::messageReceived, this, &ChatMessageModel::onMessageReceived);
    connect(tabManager, &ChatTabManager::connectionStateChanged, this, &ChatMessageModel::onConnectionStateChanged);
    connect(tabManager, &ChatTabManager::messagesUpdated, this, &ChatMessageModel::onMessagesUpdated);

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
    case ChatMessageRole:
        return QVariant::fromValue(msg);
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
    emit connectionKeyChanged();
    emit countChanged();
    emit connectionStateChanged();
}

void ChatMessageModel::scrollToBottom()
{
    // This is handled by QML ListView
}

void ChatMessageModel::loadMoreHistory()
{
    // TODO: Implement history loading from database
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
    if (!m_messages.isEmpty()) {
        const QString lastId = m_messages.last().id();
        known = messages.size() - 1;
        while (known >= 0 && messages[known].id() != lastId) known--;
    }

    if (known < 0) {
        // Nothing in common, e.g. the chat was cleared
        beginResetModel();
        m_messages = messages;
        endResetModel();
    } else if (known + 1 < messages.size()) {
        const QList<ChatMessage> added = messages.mid(known + 1);
        beginInsertRows({}, m_messages.size(), m_messages.size() + added.size() - 1);
        m_messages.append(added);
        endInsertRows();
    }

    trimHistory();
}

// The connection enforces the history limit, so follow its size
void ChatMessageModel::trimHistory()
{
    const qsizetype limit = connectionMessages().size() + (m_paused ? MAX_PAUSED_BACKLOG : 0);
    const qsizetype excess = m_messages.size() - limit;
    if (excess <= 0) return;

    beginRemoveRows({}, 0, excess - 1);
    m_messages.remove(0, excess);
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

    // Same messages with new content (emotes). The connection holds the newest
    // part of our rows, older ones were kept while paused.
    const QList<ChatMessage>& messages = connectionMessages();
    const qsizetype first = m_messages.size() - messages.size();
    if (!messages.isEmpty() && first >= 0) {
        std::copy(messages.begin(), messages.end(), m_messages.begin() + first);
        emit dataChanged(index(first), index(m_messages.size() - 1));
    }
    emit countChanged();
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
