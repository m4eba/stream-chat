#include "core/network_urls.h"
#include "twitch_emote_provider.h"
#include "core/logging.h"
#include "services/http_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>

TwitchEmoteProvider::TwitchEmoteProvider(QObject* parent)
    : EmoteProviderInterface(parent)
    , m_network(new QNetworkAccessManager(this))
{
}

void TwitchEmoteProvider::fetchGlobalEmotes()
{
    QString url = apiProxyBaseUrl() + "/twitch/emotes/global";
    qWarning() << "TwitchEmoteProvider: Fetching global emotes from" << url;

    HttpHandler::instance()->get(url, this, [this](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            qCDebug(lcEmotes) << "Twitch: Global emotes ERROR";
            emit errorOccurred("Twitch global emotes: network error");
            emit globalEmotesLoaded(QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
        QJsonArray arr;

        // Handle both direct array and {data: [...]} format
        if (doc.isArray()) {
            arr = doc.array();
        } else if (doc.isObject()) {
            arr = doc.object()["data"].toArray();
        }

        QList<Emote> emotes = parseEmotes(arr);
        qWarning() << "TwitchEmoteProvider: Loaded" << emotes.size() << "global emotes";
        emit globalEmotesLoaded(emotes);
    });
}

void TwitchEmoteProvider::fetchChannelEmotes(const QString& channelId)
{
    QString url = apiProxyBaseUrl() + "/twitch/emotes/channel/" + channelId;
    qCDebug(lcEmotes) << "Twitch: Fetching channel emotes from" << url;

    HttpHandler::instance()->get(url, this, [this, channelId](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
        QJsonArray arr;

        if (doc.isArray()) {
            arr = doc.array();
        } else if (doc.isObject()) {
            arr = doc.object()["data"].toArray();
        }

        QList<Emote> emotes = parseEmotes(arr);
        qCDebug(lcEmotes) << "Twitch: Loaded" << emotes.size() << "channel emotes for" << channelId;
        emit channelEmotesLoaded(channelId, emotes);
    });
}

void TwitchEmoteProvider::fetchUserEmotes(const QString& userId, const QString& accessToken)
{
    QNetworkRequest request{QUrl(apiProxyBaseUrl() + "/twitch/emotes/user/" + userId)};
    request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
    request.setTransferTimeout(60000);
    auto* reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, accessToken]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto document = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || !document.isArray()) {
            qCWarning(lcEmotes) << "Twitch: Failed to load the account's emotes, status" << status;
            emit userEmotesFailed(accessToken, status == 401 || status == 403);
            return;
        }

        QMap<QString, QJsonArray> byOwner;
        for (const auto& value : document.array())
            byOwner[value.toObject()["owner_name"].toString()].append(value);

        QList<EmoteSection> sections;
        for (auto it = byOwner.cbegin(); it != byOwner.cend(); ++it)
            sections.append({it.key(), parseEmotes(it.value())});
        std::sort(sections.begin(), sections.end(), [](const EmoteSection& a, const EmoteSection& b) {
            if (a.title.isEmpty() != b.title.isEmpty()) return b.title.isEmpty();
            return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
        });
        emit userEmotesLoaded(accessToken, sections);
    });
}

QList<Emote> TwitchEmoteProvider::parseEmotes(const QJsonArray& data)
{
    QList<Emote> emotes;
    emotes.reserve(data.size());

    for (const QJsonValue& val : data) {
        QJsonObject obj = val.toObject();

        QString id = obj["id"].toString();
        QString code = obj["name"].toString();

        // Check if animated
        QJsonArray formats = obj["format"].toArray();
        bool animated = false;
        for (const QJsonValue& fmt : formats) {
            if (fmt.toString() == "animated") {
                animated = true;
                break;
            }
        }

        // Get URLs from images object
        QJsonObject images = obj["images"].toObject();
        QString url1x = images["url_1x"].toString();
        QString url2x = images["url_2x"].toString();
        QString url4x = images["url_4x"].toString();

        // For animated emotes, modify URLs to use animated format
        // Twitch URLs are like: https://static-cdn.jtvnw.net/emoticons/v2/{id}/static/light/1.0
        // For animated: https://static-cdn.jtvnw.net/emoticons/v2/{id}/animated/light/1.0
        if (animated) {
            url1x.replace("/static/", "/animated/");
            url2x.replace("/static/", "/animated/");
            url4x.replace("/static/", "/animated/");
        }

        if (!id.isEmpty() && !code.isEmpty()) {
            emotes.append(Emote(id, code, EmoteProvider::Twitch,
                               QUrl(url1x), QUrl(url2x), QUrl(url4x), animated, false));
        }
    }

    return emotes;
}
