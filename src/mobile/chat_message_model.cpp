#include "chat_message_model.h"
#include "services/chat_tab_manager.h"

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

    switch (role) {
    case IdRole:
        return msg.id;
    case UserIdRole:
        return msg.userId;
    case UsernameRole:
        return msg.username;
    case DisplayNameRole:
        return msg.displayName;
    case MessageRole:
        return msg.message;
    case TimestampRole:
        return msg.timestamp;
    case UsernameColorRole:
        return msg.usernameColor.name();
    case IsActionRole:
        return msg.isAction;
    case IsFirstMessageRole:
        return msg.isFirstMessage;
    case IsReturningChatterRole:
        return msg.isReturningChatter;
    case IsDeletedRole:
        return msg.isDeleted;
    case BadgesRole: {
        QVariantList badges;
        for (const auto& badge : msg.badges) {
            QVariantMap map;
            map["id"] = badge.id;
            map["version"] = badge.version;
            map["url"] = badge.url.toString();
            badges.append(map);
        }
        return badges;
    }
    case EmotesRole: {
        QVariantList emotes;
        for (const auto& emote : msg.emotes) {
            QVariantMap map;
            map["id"] = emote.id;
            map["code"] = emote.code;
            map["url"] = emote.url.toString();
            map["start"] = emote.position.first;
            map["end"] = emote.position.second;
            emotes.append(map);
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

    int newRow = conn->messages.size() - 1;
    beginInsertRows(QModelIndex(), newRow, newRow);
    endInsertRows();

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

    beginResetModel();
    endResetModel();
    emit countChanged();
}

QVariantList ChatMessageModel::parseMessageElements(const ChatMessage& msg) const
{
    QVariantList elements;

    // Build a map of emote positions
    QMap<int, const ParsedEmote*> emoteStarts;
    for (const auto& emote : msg.emotes) {
        emoteStarts[emote.position.first] = &emote;
    }

    int pos = 0;
    QString text = msg.message;

    while (pos < text.length()) {
        if (emoteStarts.contains(pos)) {
            const ParsedEmote* emote = emoteStarts[pos];

            QVariantMap elem;
            elem["type"] = "emote";
            elem["id"] = emote->id;
            elem["code"] = emote->code;
            elem["url"] = emote->url.toString();
            elements.append(elem);

            pos = emote->position.second + 1;
        } else {
            // Find next emote or end of string
            int nextEmote = text.length();
            for (auto it = emoteStarts.begin(); it != emoteStarts.end(); ++it) {
                if (it.key() > pos && it.key() < nextEmote) {
                    nextEmote = it.key();
                }
            }

            QString textPart = text.mid(pos, nextEmote - pos);
            if (!textPart.isEmpty()) {
                QVariantMap elem;
                elem["type"] = "text";
                elem["text"] = textPart;
                elements.append(elem);
            }

            pos = nextEmote;
        }
    }

    return elements;
}
