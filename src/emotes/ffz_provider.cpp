#include "ffz_provider.h"
#include "core/logging.h"
#include "services/curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcessEnvironment>

// Initialize URL with environment variable support for test mode
const QString FFZProvider::API_BASE_URL = []() {
#ifdef ENABLE_TEST_MODE
    QString envUrl = QProcessEnvironment::systemEnvironment().value("STREAMCHAT_FFZ_API_URL");
    if (!envUrl.isEmpty()) {
        return envUrl;
    }
#endif
    return QString("https://api.frankerfacez.com/v1");
}();

FFZProvider::FFZProvider(QObject* parent)
    : EmoteProviderInterface(parent)
{
}

void FFZProvider::fetchGlobalEmotes()
{
    QString url = API_BASE_URL + "/set/global";
    qCDebug(lcEmotesFFZ) << "FFZ: Fetching global emotes from" << url;

    CurlMultiHandler::instance()->get(url, [this](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            emit errorOccurred("FFZ global emotes: " + error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        QJsonObject obj = doc.object();

        QList<Emote> emotes;

        // FFZ returns emotes in "sets" object
        QJsonObject sets = obj["sets"].toObject();
        for (const QString& setId : sets.keys()) {
            QJsonObject set = sets[setId].toObject();
            QJsonArray emotesArray = set["emoticons"].toArray();

            for (const QJsonValue& val : emotesArray) {
                emotes.append(parseEmote(val.toObject()));
            }
        }

        qCDebug(lcEmotesFFZ) << "FFZ: Loaded" << emotes.size() << "global emotes";
        emit globalEmotesLoaded(emotes);
    });
}

void FFZProvider::fetchChannelEmotes(const QString& channelId)
{
    QString url = API_BASE_URL + "/room/id/" + channelId;

    CurlMultiHandler::instance()->get(url, [this, channelId](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        QJsonObject obj = doc.object();

        QList<Emote> emotes;

        QJsonObject sets = obj["sets"].toObject();
        for (const QString& setId : sets.keys()) {
            QJsonObject set = sets[setId].toObject();
            QJsonArray emotesArray = set["emoticons"].toArray();

            for (const QJsonValue& val : emotesArray) {
                emotes.append(parseEmote(val.toObject()));
            }
        }

        emit channelEmotesLoaded(channelId, emotes);
    });
}

Emote FFZProvider::parseEmote(const QJsonObject& obj)
{
    QString id = QString::number(obj["id"].toInt());
    QString name = obj["name"].toString();

    // Use animated URLs if available, otherwise static
    bool animated = obj["animated"].toObject().contains("1");
    QJsonObject urls = animated ? obj["animated"].toObject() : obj["urls"].toObject();

    QUrl url1x, url2x, url4x;

    if (urls.contains("1")) {
        QString urlStr = urls["1"].toString();
        url1x = QUrl(urlStr.startsWith("http") ? urlStr : "https:" + urlStr);
    }
    if (urls.contains("2")) {
        QString urlStr = urls["2"].toString();
        url2x = QUrl(urlStr.startsWith("http") ? urlStr : "https:" + urlStr);
    }
    if (urls.contains("4")) {
        QString urlStr = urls["4"].toString();
        url4x = QUrl(urlStr.startsWith("http") ? urlStr : "https:" + urlStr);
    }

    // FFZ modifier/zero-width emotes have the "modifier" flag
    bool zeroWidth = obj["modifier"].toBool();

    // FFZ provides dimensions
    int width = obj["width"].toInt();
    int height = obj["height"].toInt();

    return Emote(id, name, EmoteProvider::FrankerFaceZ, url1x, url2x, url4x, animated, zeroWidth, width, height);
}
