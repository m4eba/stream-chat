#ifndef TWITCH_CHAT_PROVIDER_H
#define TWITCH_CHAT_PROVIDER_H

#include "providers/chat_provider.h"
#include "twitch_api.h"
#include <QWebSocket>
#include <QTimer>
#include <QHash>
#include <QJsonArray>

class TwitchChatProvider : public ChatProvider {
    Q_OBJECT

public:
    explicit TwitchChatProvider(QObject* parent = nullptr);
    ~TwitchChatProvider();

    void setClientId(const QString& clientId);

    PlatformType platform() const override { return PlatformType::Twitch; }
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
    ChatMessage parseVodComment(const QJsonObject& comment);  // From the chat of a VOD

    TwitchApi* api() const { return m_api; }

private slots:
    void onConnected();
    void onDisconnected();
    void onTextMessageReceived(const QString& message);
    void onError(QAbstractSocket::SocketError error);
    void onPingTimer();
    void onUsersReceived(const QJsonArray& users);
    void onStreamsReceived(const QJsonArray& streams);

private:
    void setConnectionState(ConnectionState state);
    void authenticate();
    void joinChannel();
    // One protocol line: its tags, and the rest from the command on
    struct IrcLine {
        QHash<QString, QString> tags;
        QString command;
        QString message;
        QString text() const;  // What follows the colon
    };
    static IrcLine splitIrcLine(const QString& rawMessage);
    void parseIrcMessage(const QString& rawMessage);

    ChatMessage parsePrivMsg(const QString& raw, const QHash<QString, QString>& tags);
    ChatUser parseUser(const QHash<QString, QString>& tags);
    QList<UserBadge> parseBadges(const QString& badgeString);

    void handleClearChat(const QHash<QString, QString>& tags, const QString& message);
    void handleClearMsg(const QHash<QString, QString>& tags);
    void handleUserNotice(const QHash<QString, QString>& tags, const QString& message);
    // The line shown for a sub or raid; invalid for other notices
    ChatMessage userNoticeMessage(const QHash<QString, QString>& tags) const;
    void handleRoomState(const QHash<QString, QString>& tags);

    QWebSocket* m_webSocket;
    TwitchApi* m_api;
    QTimer* m_pingTimer;
    QTimer* m_reconnectTimer;

    ConnectionState m_connectionState = ConnectionState::Disconnected;
    AuthStatePtr m_authState;

    QString m_channelId;
    QString m_channelName;
    QString m_clientId;

    bool m_shouldReconnect = false;
    int m_reconnectAttempts = 0;
    static const int MAX_RECONNECT_ATTEMPTS = 5;
    static const QString IRC_URL;
    QString m_ircUrl;

    // Channel info for sidebar
    QUrl m_profileImageUrl;
    bool m_pendingStreamFetch = false;
};

#endif // TWITCH_CHAT_PROVIDER_H
