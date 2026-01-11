#include "twitch_api.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QUrlQuery>

const QString TwitchApi::API_BASE_URL = "https://api.twitch.tv/helix";

TwitchApi::TwitchApi(QObject* parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

void TwitchApi::setClientId(const QString& clientId)
{
    m_clientId = clientId;
}

void TwitchApi::setAccessToken(const QString& token)
{
    m_accessToken = token;
}

void TwitchApi::makeRequest(const QString& endpoint, const QString& signalName, const QVariant& context)
{
    QUrl url(API_BASE_URL + endpoint);
    QNetworkRequest request(url);

    request.setRawHeader("Client-ID", m_clientId.toUtf8());
    request.setRawHeader("Authorization", ("Bearer " + m_accessToken).toUtf8());

    QNetworkReply* reply = m_networkManager->get(request);
    reply->setProperty("signalName", signalName);
    reply->setProperty("context", context);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            emit errorOccurred(reply->errorString());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();
        QString signalName = reply->property("signalName").toString();
        QVariant context = reply->property("context");

        QJsonArray data = obj["data"].toArray();

        if (signalName == "users") {
            emit usersReceived(data);
        } else if (signalName == "channelInfo") {
            emit channelInfoReceived(data.isEmpty() ? QJsonObject() : data[0].toObject());
        } else if (signalName == "searchChannels") {
            emit channelsSearched(data);
        } else if (signalName == "streams") {
            emit streamsReceived(data);
        } else if (signalName == "globalBadges") {
            emit globalBadgesReceived(data);
        } else if (signalName == "channelBadges") {
            emit channelBadgesReceived(context.toString(), data);
        } else if (signalName == "globalEmotes") {
            emit globalEmotesReceived(data);
        } else if (signalName == "channelEmotes") {
            emit channelEmotesReceived(context.toString(), data);
        } else if (signalName == "chatSettings") {
            emit chatSettingsReceived(data.isEmpty() ? QJsonObject() : data[0].toObject());
        }
    });
}

void TwitchApi::getUsers(const QStringList& logins)
{
    QString endpoint = "/users?";
    QStringList params;
    for (const QString& login : logins) {
        params << "login=" + login;
    }
    endpoint += params.join("&");
    makeRequest(endpoint, "users");
}

void TwitchApi::getUsersById(const QStringList& ids)
{
    QString endpoint = "/users?";
    QStringList params;
    for (const QString& id : ids) {
        params << "id=" + id;
    }
    endpoint += params.join("&");
    makeRequest(endpoint, "users");
}

void TwitchApi::getChannelInfo(const QString& broadcasterId)
{
    makeRequest("/channels?broadcaster_id=" + broadcasterId, "channelInfo");
}

void TwitchApi::searchChannels(const QString& query, int maxResults)
{
    QString endpoint = "/search/channels?query=" + QUrl::toPercentEncoding(query) +
                       "&first=" + QString::number(maxResults);
    makeRequest(endpoint, "searchChannels");
}

void TwitchApi::getStreams(const QStringList& userIds)
{
    QString endpoint = "/streams?";
    QStringList params;
    for (const QString& id : userIds) {
        params << "user_id=" + id;
    }
    endpoint += params.join("&");
    makeRequest(endpoint, "streams");
}

void TwitchApi::getStreamByUser(const QString& userId)
{
    makeRequest("/streams?user_id=" + userId, "streams");
}

void TwitchApi::getGlobalBadges()
{
    makeRequest("/chat/badges/global", "globalBadges");
}

void TwitchApi::getChannelBadges(const QString& broadcasterId)
{
    makeRequest("/chat/badges?broadcaster_id=" + broadcasterId, "channelBadges", broadcasterId);
}

void TwitchApi::getGlobalEmotes()
{
    makeRequest("/chat/emotes/global", "globalEmotes");
}

void TwitchApi::getChannelEmotes(const QString& broadcasterId)
{
    makeRequest("/chat/emotes?broadcaster_id=" + broadcasterId, "channelEmotes", broadcasterId);
}

void TwitchApi::getChatSettings(const QString& broadcasterId)
{
    makeRequest("/chat/settings?broadcaster_id=" + broadcasterId, "chatSettings");
}
