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
    }
}

int ChatMessageModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;

    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    return conn ? conn->messages.size() : 0;
}

QVariant ChatMessageModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) return QVariant();

    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    if (!conn || index.row() >= conn->messages.size()) return QVariant();

    const ChatMessage& msg = conn->messages.at(index.row());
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
        m_lastKnownCount = conn->messages.size();
    } else {
        m_state = ConnectionState::Disconnected;
        m_lastKnownCount = 0;
    }

    endResetModel();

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

void ChatMessageModel::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    if (key != m_connectionKey) return;
    Q_UNUSED(message)

    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    if (!conn) return;

    int actualCount = conn->messages.size();
    int modelCount = m_lastKnownCount;

    if (actualCount > modelCount) {
        // Insert all new rows
        beginInsertRows(QModelIndex(), modelCount, actualCount - 1);
        m_lastKnownCount = actualCount;
        endInsertRows();

        emit countChanged();
        emit newMessageReceived();
    } else if (actualCount < modelCount) {
        // Messages were removed - do a full reset
        beginResetModel();
        m_lastKnownCount = actualCount;
        endResetModel();
        emit countChanged();
    }
    // If equal, nothing changed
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

    beginResetModel();
    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    m_lastKnownCount = conn ? conn->messages.size() : 0;
    endResetModel();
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
