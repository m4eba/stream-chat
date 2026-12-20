#ifndef CHAT_PROVIDER_H
#define CHAT_PROVIDER_H

#include <QObject>
#include <QStringList>
#include <memory>
#include "core/models/platform_type.h"
#include "core/models/connection_state.h"
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/auth_state.h"

class ChatProvider : public QObject {
    Q_OBJECT

public:
    explicit ChatProvider(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~ChatProvider() = default;

    virtual PlatformType platform() const = 0;
    virtual ConnectionState connectionState() const = 0;

    virtual void setAuthState(AuthStatePtr authState) = 0;
    virtual AuthStatePtr authState() const = 0;

    virtual void connectToChannel(const QString& channelId, const QString& channelName) = 0;
    virtual void disconnectFromChannel() = 0;
    virtual void reconnectToChannel() = 0;

    virtual void sendMessage(const QString& message) = 0;
    virtual void sendReply(const QString& message, const QString& replyToId) = 0;

    virtual QString currentChannelId() const = 0;
    virtual QString currentChannelName() const = 0;

    // For parsing a channel's messages without connecting to it
    virtual void setChannel(const QString& channelId, const QString& channelName) { Q_UNUSED(channelId) Q_UNUSED(channelName) }

    // The chat messages in logged protocol data, oldest first. Nothing is emitted or
    // sent. Deleted messages are marked, and a cleared chat drops what came before.
    virtual QList<ChatMessage> parseRawLog(const QStringList& lines) { Q_UNUSED(lines) return {}; }

protected:
    static void markDeleted(QList<ChatMessage>& messages, const QString& messageId) {
        for (ChatMessage& message : messages) {
            if (message.id() == messageId) message.setDeleted(true);
        }
    }

signals:
    void connectionStateChanged(ConnectionState state);
    void messageReceived(const ChatMessage& message);
    void eventReceived(ChatEventPtr event);
    void rawMessageReceived(const QString& rawData);  // Raw protocol data (IRC line / JSON) for logging
    void errorOccurred(const QString& error);
    void selfUserUpdated(const ChatUser& user);  // Emitted when we receive info about our own user (badges, color)
    void channelInfoUpdated(const QUrl& profileImageUrl, bool isLive, int viewerCount);  // Emitted when channel info is available
    void channelIdResolved(const QString& numericId);  // Emitted when platform provides numeric channel ID (e.g., from Twitch ROOMSTATE)
};

using ChatProviderPtr = std::shared_ptr<ChatProvider>;

#endif // CHAT_PROVIDER_H
