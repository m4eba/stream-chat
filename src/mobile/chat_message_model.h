#ifndef CHAT_MESSAGE_MODEL_H
#define CHAT_MESSAGE_MODEL_H

#include <QAbstractListModel>
#include <QQmlEngine>
#include "services/chat_connection_manager.h"
#include "core/models/chat_message.h"

/**
 * QML model for chat messages in a connection.
 * Used by ListView to display messages.
 */
class ChatMessageModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(QString connectionKey READ connectionKey WRITE setConnectionKey NOTIFY connectionKeyChanged)
    // While paused, old messages are kept so the ones being read stay in place
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(int newWhilePaused READ newWhilePaused NOTIFY newWhilePausedChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        UserIdRole,
        UsernameRole,
        DisplayNameRole,
        MessageRole,
        TimestampRole,
        UsernameColorRole,
        IsActionRole,
        IsFirstMessageRole,
        IsReturningChatterRole,
        IsDeletedRole,
        BadgesRole,
        EmotesRole,
        ElementsRole,  // Pre-parsed message elements (text + emotes)
        ChatMessageRole  // The ChatMessage itself, for MessagePaintedItem
    };
    Q_ENUM(Roles)

    explicit ChatMessageModel(QObject* parent = nullptr);
    explicit ChatMessageModel(const ConnectionKey& key, QObject* parent = nullptr);

    QString connectionKey() const;
    void setConnectionKey(const QString& key);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return rowCount(); }
    QString connectionState() const;

    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    int newWhilePaused() const { return m_newWhilePaused; }

    Q_INVOKABLE void scrollToBottom();
    Q_INVOKABLE void loadMoreHistory();

signals:
    void countChanged();
    void connectionStateChanged();
    void connectionKeyChanged();
    void newMessageReceived();
    void pausedChanged();
    void newWhilePausedChanged();

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onMessagesUpdated(const ConnectionKey& key);

private:
    QVariantList parseMessageElements(const ChatMessage& msg) const;
    const QList<ChatMessage>& connectionMessages() const;
    void syncMessages();
    void trimHistory();
    void setNewWhilePaused(int count);

    static const int MAX_PAUSED_BACKLOG = 5000;  // Messages kept beyond the history limit

    ConnectionKey m_connectionKey;
    ConnectionState m_state = ConnectionState::Disconnected;
    QList<ChatMessage> m_messages;
    bool m_paused = false;
    int m_newWhilePaused = 0;
};

#endif // CHAT_MESSAGE_MODEL_H
