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
        ElementsRole  // Pre-parsed message elements (text + emotes)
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

    Q_INVOKABLE void scrollToBottom();
    Q_INVOKABLE void loadMoreHistory();

signals:
    void countChanged();
    void connectionStateChanged();
    void connectionKeyChanged();
    void newMessageReceived();

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onMessagesUpdated(const ConnectionKey& key);

private:
    QVariantList parseMessageElements(const ChatMessage& msg) const;

    ConnectionKey m_connectionKey;
    ConnectionState m_state = ConnectionState::Disconnected;
    QList<ChatMessage> m_messages;
};

#endif // CHAT_MESSAGE_MODEL_H
