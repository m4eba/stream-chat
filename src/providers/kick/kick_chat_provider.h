#ifndef KICK_CHAT_PROVIDER_H
#define KICK_CHAT_PROVIDER_H

#include "providers/chat_provider.h"
#include <QWebSocket>
#include <QTimer>
#include <QMap>

class KickChatProvider : public ChatProvider {
    Q_OBJECT

public:
    explicit KickChatProvider(QObject* parent = nullptr);
    KickChatProvider(const QUrl& websocketUrl, const QUrl& channelApiUrl,
                     const QUrl& chatApiUrl, QObject* parent = nullptr);
    ~KickChatProvider();

    PlatformType platform() const override { return PlatformType::Kick; }
    ConnectionState connectionState() const override { return m_connectionState; }

    void setAuthState(AuthStatePtr authState) override;
    AuthStatePtr authState() const override { return m_authState; }

    void connectToChannel(const QString& channelId, const QString& channelName) override;
    void disconnectFromChannel() override;
    void reconnectToChannel() override;

    void sendMessage(const QString& message) override;
    void sendReply(const QString& message, const QString& replyToId) override;

    QString currentChannelId() const override { return m_channelId; }
    QString currentChannelName() const override { return m_channelName; }

    void setChannel(const QString& channelId, const QString& channelName) override;
    QList<ChatMessage> parseRawLog(const QStringList& lines) override;
    ChatMessage parseMessage(const QJsonObject& data);  // Invalid if data is incomplete
    void loadSubscriberBadges(const QJsonArray& badges);

private slots:
    void onConnected();
    void onDisconnected();
    void onTextMessageReceived(const QString& message);
    void onError(QAbstractSocket::SocketError error);

private:
    void setConnectionState(ConnectionState state);
    void fetchChannelInfo();
    void subscribeToChatroom();
    void sendChatRequest(const QString& message, const QString& replyToId);
    static QJsonObject frameData(const QJsonObject& frame);
    void parseEvent(const QString& event, const QJsonObject& data);
    QUrl getBadgeImageUrl(const QString& badgeType, int count = 0);

    QWebSocket* m_webSocket;
    QTimer* m_reconnectTimer;
    QTimer* m_heartbeatTimer;
    QUrl m_websocketUrl;
    QUrl m_channelApiUrl;
    QUrl m_chatApiUrl;
    quint64 m_connectionGeneration = 0;
    bool m_shouldReconnect = false;
    bool m_waitingForPong = false;

    ConnectionState m_connectionState = ConnectionState::Disconnected;
    AuthStatePtr m_authState;

    QString m_channelId;
    QString m_channelName;
    QString m_chatroomId;
    QString m_broadcasterUserId;  // Used for sending messages via API

    // Channel subscriber badges: months -> image URL
    QMap<int, QString> m_subscriberBadges;

    int m_reconnectAttempts = 0;
    static const int MAX_RECONNECT_ATTEMPTS = 5;
    static const QString PUSHER_URL;

};

#endif // KICK_CHAT_PROVIDER_H
