#include "twitch_emote_provider.h"
#include "core/logging.h"
#include "services/curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

const QString TwitchEmoteProvider::PROXY_URL = "http://localhost:8688";

TwitchEmoteProvider::TwitchEmoteProvider(QObject* parent)
    : EmoteProviderInterface(parent)
{
}

void TwitchEmoteProvider::fetchGlobalEmotes()
{
    QString url = PROXY_URL + "/twitch/emotes/global";
    qWarning() << "TwitchEmoteProvider: Fetching global emotes from" << url;

    CurlMultiHandler::instance()->get(url, [this](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qCDebug(lcEmotes) << "Twitch: Global emotes ERROR:" << error;
            emit errorOccurred("Twitch global emotes: " + error);
            emit globalEmotesLoaded(QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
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
    QString url = PROXY_URL + "/twitch/emotes/channel/" + channelId;
    qCDebug(lcEmotes) << "Twitch: Fetching channel emotes from" << url;

    CurlMultiHandler::instance()->get(url, [this, channelId](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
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
