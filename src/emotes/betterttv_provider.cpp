#include "betterttv_provider.h"
#include "core/logging.h"
#ifdef MOBILE_BUILD
#include "services/http_handler.h"
#else
#include "services/curl_multi_handler.h"
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcessEnvironment>

// Initialize URLs with environment variable support for test mode
const QString BetterTTVProvider::API_BASE_URL = []() {
#ifdef ENABLE_TEST_MODE
    QString envUrl = QProcessEnvironment::systemEnvironment().value("STREAMCHAT_BTTV_API_URL");
    if (!envUrl.isEmpty()) {
        return envUrl;
    }
#endif
    return QString("https://api.betterttv.net/3");
}();

const QString BetterTTVProvider::CDN_BASE_URL = "https://cdn.betterttv.net/emote";

BetterTTVProvider::BetterTTVProvider(QObject* parent)
    : EmoteProviderInterface(parent)
{
}

void BetterTTVProvider::fetchGlobalEmotes()
{
    QString url = API_BASE_URL + "/cached/emotes/global";
    qCDebug(lcEmotesBTTV) << "BTTV: Fetching global emotes from" << url;

#ifdef MOBILE_BUILD
    HttpHandler::instance()->get(url, this, [this](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            qCDebug(lcEmotesBTTV) << "BTTV: Global emotes ERROR";
            emit errorOccurred("BTTV global emotes: network error");
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
#else
    CurlMultiHandler::instance()->get(url, [this](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qCDebug(lcEmotesBTTV) << "BTTV: Global emotes ERROR:" << error;
            emit errorOccurred("BTTV global emotes: " + error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
#endif
        QJsonArray arr = doc.array();

        QList<Emote> emotes;
        for (const QJsonValue& val : arr) {
            emotes.append(parseEmote(val.toObject()));
        }

        qCDebug(lcEmotesBTTV) << "BTTV: Loaded" << emotes.size() << "global emotes";
        emit globalEmotesLoaded(emotes);
    });
}

void BetterTTVProvider::fetchChannelEmotes(const QString& channelId)
{
    QString url = API_BASE_URL + "/cached/users/twitch/" + channelId;

#ifdef MOBILE_BUILD
    HttpHandler::instance()->get(url, this, [this, channelId](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
#else
    CurlMultiHandler::instance()->get(url, [this, channelId](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
#endif
        QJsonObject obj = doc.object();

        QList<Emote> emotes;

        // Channel emotes
        QJsonArray channelEmotes = obj["channelEmotes"].toArray();
        for (const QJsonValue& val : channelEmotes) {
            emotes.append(parseEmote(val.toObject()));
        }

        // Shared emotes
        QJsonArray sharedEmotes = obj["sharedEmotes"].toArray();
        for (const QJsonValue& val : sharedEmotes) {
            emotes.append(parseEmote(val.toObject(), true));
        }

        emit channelEmotesLoaded(channelId, emotes);
    });
}

Emote BetterTTVProvider::parseEmote(const QJsonObject& obj, bool isShared)
{
    Q_UNUSED(isShared)

    QString id = obj["id"].toString();
    QString code = obj["code"].toString();
    bool animated = obj["animated"].toBool() || obj["imageType"].toString() == "gif";

    QString url1x = QString("%1/%2/1x").arg(CDN_BASE_URL, id);
    QString url2x = QString("%1/%2/2x").arg(CDN_BASE_URL, id);
    QString url4x = QString("%1/%2/3x").arg(CDN_BASE_URL, id);

    return Emote(id, code, EmoteProvider::BetterTTV,
                 QUrl(url1x), QUrl(url2x), QUrl(url4x), animated, false);
}
