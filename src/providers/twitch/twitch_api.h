#ifndef TWITCH_API_H
#define TWITCH_API_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QJsonArray>
#include "core/models/channel.h"
#include "core/models/chat_user.h"

class TwitchApi : public QObject {
    Q_OBJECT

public:
    explicit TwitchApi(QObject* parent = nullptr);

    void setClientId(const QString& clientId);
    void setAccessToken(const QString& token);

    // User API
    void getUsers(const QStringList& logins);
    void getUsersById(const QStringList& ids);

    // Channel API
    void getChannelInfo(const QString& broadcasterId);
    void searchChannels(const QString& query, int maxResults = 20);

    // Stream API
    void getStreams(const QStringList& userIds);
    void getStreamByUser(const QString& userId);

    // Badge API
    void getGlobalBadges();
    void getChannelBadges(const QString& broadcasterId);

    // Emote API
    void getGlobalEmotes();
    void getChannelEmotes(const QString& broadcasterId);

    // Chat settings
    void getChatSettings(const QString& broadcasterId);

signals:
    void usersReceived(const QJsonArray& users);
    void channelInfoReceived(const QJsonObject& channel);
    void channelsSearched(const QJsonArray& channels);
    void streamsReceived(const QJsonArray& streams);
    void globalBadgesReceived(const QJsonArray& badges);
    void channelBadgesReceived(const QString& channelId, const QJsonArray& badges);
    void globalEmotesReceived(const QJsonArray& emotes);
    void channelEmotesReceived(const QString& channelId, const QJsonArray& emotes);
    void chatSettingsReceived(const QJsonObject& settings);
    void errorOccurred(const QString& error);

private:
    void makeRequest(const QString& endpoint, const QString& signalName, const QVariant& context = QVariant());

    QNetworkAccessManager* m_networkManager;
    QString m_clientId;
    QString m_accessToken;

    static const QString API_BASE_URL;
};

#endif // TWITCH_API_H
