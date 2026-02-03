#ifndef KICK_CHAT_PROVIDER_H
#define KICK_CHAT_PROVIDER_H

#include "providers/chat_provider.h"
#include <QWebSocket>
#include <QTimer>
#include <QMap>
#include <QNetworkAccessManager>

class KickChatProvider : public ChatProvider {
    Q_OBJECT

public:
    explicit KickChatProvider(QObject* parent = nullptr);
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
    void parseMessage(const QJsonObject& data);
    void parseEvent(const QString& event, const QJsonObject& data);
    QUrl getBadgeImageUrl(const QString& badgeType, int count = 0);

    QWebSocket* m_webSocket;
    QTimer* m_reconnectTimer;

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
    static const QString PROXY_URL;

    QNetworkAccessManager* m_networkManager;
};

#endif // KICK_CHAT_PROVIDER_H
