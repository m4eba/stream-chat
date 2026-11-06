#include "seventv_provider.h"
#include "core/logging.h"
#ifdef MOBILE_BUILD
#include "services/http_handler.h"
#else
#include "services/curl_multi_handler.h"
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QProcessEnvironment>

// Initialize URLs with environment variable support for test mode
const QString SevenTVProvider::API_BASE_URL = []() {
#ifdef ENABLE_TEST_MODE
    QString envUrl = QProcessEnvironment::systemEnvironment().value("STREAMCHAT_7TV_API_URL");
    if (!envUrl.isEmpty()) {
        return envUrl;
    }
#endif
    return QString("https://7tv.io/v3");
}();

const QString SevenTVProvider::CDN_BASE_URL = "https://cdn.7tv.app/emote";

const QString SevenTVProvider::EVENTS_URL = []() {
#ifdef ENABLE_TEST_MODE
    QString envUrl = QProcessEnvironment::systemEnvironment().value("STREAMCHAT_7TV_WS_URL");
    if (!envUrl.isEmpty()) {
        return envUrl;
    }
#endif
    return QString("wss://events.7tv.io/v3");
}();

SevenTVProvider::SevenTVProvider(QObject* parent)
    : EmoteProviderInterface(parent)
    , m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
{
    connect(m_webSocket, &QWebSocket::connected, this, &SevenTVProvider::onWebSocketConnected);
    connect(m_webSocket, &QWebSocket::disconnected, this, &SevenTVProvider::onWebSocketDisconnected);
    connect(m_webSocket, &QWebSocket::textMessageReceived, this, &SevenTVProvider::onWebSocketMessage);
}

void SevenTVProvider::fetchGlobalEmotes()
{
    QString url = API_BASE_URL + "/emote-sets/global";
    qCDebug(lcEmotes7TV) << "7TV: Fetching global emotes from" << url;

#ifdef MOBILE_BUILD
    HttpHandler::instance()->get(url, this, [this](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            qCDebug(lcEmotes7TV) << "7TV: Global emotes ERROR";
            emit errorOccurred("7TV global emotes: network error");
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
#else
    CurlMultiHandler::instance()->get(url, [this](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qCDebug(lcEmotes7TV) << "7TV: Global emotes ERROR:" << error;
            emit errorOccurred("7TV global emotes: " + error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
#endif
        QJsonObject obj = doc.object();
        QJsonArray emoteArray = obj["emotes"].toArray();

        QList<Emote> emotes;
        for (const QJsonValue& val : emoteArray) {
            emotes.append(parseEmote(val.toObject()));
        }

        qCDebug(lcEmotes7TV) << "7TV: Loaded" << emotes.size() << "global emotes";

        emit globalEmotesLoaded(emotes);
    });
}

void SevenTVProvider::fetchChannelEmotes(const QString& channelId)
{
    // 7TV API requires numeric Twitch user ID, not username
    bool isNumeric = false;
    channelId.toLongLong(&isNumeric);
    if (!isNumeric) {
        qCDebug(lcEmotes7TV) << "[7TV] Skipping channel emotes for non-numeric ID:" << channelId;
        emit channelEmotesLoaded(channelId, QList<Emote>());
        return;
    }

    QString url = API_BASE_URL + "/users/twitch/" + channelId;
    qCDebug(lcEmotes7TV) << "[7TV] Fetching channel emotes for" << channelId << "from" << url;

#ifdef MOBILE_BUILD
    HttpHandler::instance()->get(url, this, [this, channelId](HttpHandler::Result result, const QByteArray& response) {
        qCDebug(lcEmotes7TV) << "[7TV] Channel emotes response for" << channelId;

        if (result != HttpHandler::Result::Success) {
            qCDebug(lcEmotes7TV) << "[7TV] Channel emotes ERROR";
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
#else
    CurlMultiHandler::instance()->get(url, [this, channelId](CURLcode result, const std::string& response) {
        qCDebug(lcEmotes7TV) << "[7TV] Channel emotes response for" << channelId << "result:" << result;

        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qCDebug(lcEmotes7TV) << "[7TV] Channel emotes ERROR:" << error;
            // Don't emit error for 404 (channel has no 7TV emotes)
            if (result != CURLE_HTTP_RETURNED_ERROR) {
                emit errorOccurred("7TV channel emotes: " + error);
            }
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
#endif
        QJsonObject obj = doc.object();
        QJsonObject emoteSet = obj["emote_set"].toObject();
        QJsonArray emoteArray = emoteSet["emotes"].toArray();

        QList<Emote> emotes;
        for (const QJsonValue& val : emoteArray) {
            emotes.append(parseEmote(val.toObject()));
        }

        qCDebug(lcEmotes7TV) << "[7TV] Loaded" << emotes.size() << "channel emotes for" << channelId;
        if (!emotes.isEmpty()) {
            qCDebug(lcEmotes7TV) << "[7TV] Sample emotes:" << emotes.first().code() << emotes.last().code();
        }

        emit channelEmotesLoaded(channelId, emotes);
    });
}

Emote SevenTVProvider::parseEmote(const QJsonObject& obj)
{
    QString id = obj["id"].toString();
    QString name = obj["name"].toString();

    QJsonObject data = obj["data"].toObject();
    bool animated = data["animated"].toBool();

    // 7TV emotes can be "zero-width" modifiers
    int flags = obj["flags"].toInt();
    bool zeroWidth = (flags & 1) != 0; // ZERO_WIDTH flag

    QJsonObject host = data["host"].toObject();
    QString baseUrl = host["url"].toString();
    QJsonArray files = host["files"].toArray();

    QUrl url1x, url2x, url4x;
    int width1x = 0, height1x = 0;

    for (const QJsonValue& fileVal : files) {
        QJsonObject file = fileVal.toObject();
        QString fileName = file["name"].toString();
        QString format = file["format"].toString();

        // Prefer WEBP format
        if (format != "WEBP") continue;

        QString fullUrl = "https:" + baseUrl + "/" + fileName;

        if (fileName.contains("1x")) {
            url1x = QUrl(fullUrl);
            width1x = file["width"].toInt();
            height1x = file["height"].toInt();
        } else if (fileName.contains("2x")) {
            url2x = QUrl(fullUrl);
        } else if (fileName.contains("4x") || fileName.contains("3x")) {
            url4x = QUrl(fullUrl);
        }
    }

    // Fallback to any available format if WEBP not found
    if (url1x.isEmpty()) {
        for (const QJsonValue& fileVal : files) {
            QJsonObject file = fileVal.toObject();
            QString fileName = file["name"].toString();
            QString fullUrl = "https:" + baseUrl + "/" + fileName;

            if (fileName.contains("1x") && url1x.isEmpty()) {
                url1x = QUrl(fullUrl);
                width1x = file["width"].toInt();
                height1x = file["height"].toInt();
            } else if (fileName.contains("2x") && url2x.isEmpty()) {
                url2x = QUrl(fullUrl);
            } else if ((fileName.contains("4x") || fileName.contains("3x")) && url4x.isEmpty()) {
                url4x = QUrl(fullUrl);
            }
        }
    }

    return Emote(id, name, EmoteProvider::SevenTV, url1x, url2x, url4x, animated, zeroWidth, width1x, height1x);
}

void SevenTVProvider::subscribeToChannel(const QString& channelId)
{
    if (!m_subscriptions.contains(channelId)) {
        m_subscriptions.append(channelId);

        if (!m_wsConnected) {
            connectWebSocket();
        } else {
            // Send subscription message
            QJsonObject msg;
            msg["op"] = 35; // SUBSCRIBE
            QJsonObject data;
            data["type"] = "emote_set.update";
            QJsonObject condition;
            condition["object_id"] = channelId;
            data["condition"] = condition;
            msg["d"] = data;

            m_webSocket->sendTextMessage(QJsonDocument(msg).toJson(QJsonDocument::Compact));
        }
    }
}

void SevenTVProvider::unsubscribeFromChannel(const QString& channelId)
{
    m_subscriptions.removeAll(channelId);

    if (m_wsConnected) {
        QJsonObject msg;
        msg["op"] = 36; // UNSUBSCRIBE
        QJsonObject data;
        data["type"] = "emote_set.update";
        QJsonObject condition;
        condition["object_id"] = channelId;
        data["condition"] = condition;
        msg["d"] = data;

        m_webSocket->sendTextMessage(QJsonDocument(msg).toJson(QJsonDocument::Compact));
    }
}

void SevenTVProvider::connectWebSocket()
{
    m_webSocket->open(QUrl(EVENTS_URL));
}

void SevenTVProvider::onWebSocketConnected()
{
    m_wsConnected = true;

    // Subscribe to all pending channels
    for (const QString& channelId : m_subscriptions) {
        QJsonObject msg;
        msg["op"] = 35; // SUBSCRIBE
        QJsonObject data;
        data["type"] = "emote_set.update";
        QJsonObject condition;
        condition["object_id"] = channelId;
        data["condition"] = condition;
        msg["d"] = data;

        m_webSocket->sendTextMessage(QJsonDocument(msg).toJson(QJsonDocument::Compact));
    }
}

void SevenTVProvider::onWebSocketDisconnected()
{
    m_wsConnected = false;

    // Try to reconnect after 5 seconds
    QTimer::singleShot(5000, this, &SevenTVProvider::connectWebSocket);
}

void SevenTVProvider::onWebSocketMessage(const QString& message)
{
    QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    QJsonObject obj = doc.object();

    int op = obj["op"].toInt();

    if (op == 0) { // DISPATCH
        QJsonObject data = obj["d"].toObject();
        QString type = data["type"].toString();

        if (type == "emote_set.update") {
            QJsonObject body = data["body"].toObject();
            QString channelId = body["id"].toString();

            QJsonArray pushed = body["pushed"].toArray();
            QJsonArray pulled = body["pulled"].toArray();
            QJsonArray updated = body["updated"].toArray();

            for (const QJsonValue& val : pushed) {
                QJsonObject emoteData = val.toObject()["value"].toObject();
                Emote emote = parseEmote(emoteData);
                emit emoteAdded(channelId, emote);
            }

            for (const QJsonValue& val : pulled) {
                QJsonObject oldValue = val.toObject()["old_value"].toObject();
                QString emoteId = oldValue["id"].toString();
                emit emoteRemoved(channelId, emoteId);
            }

            for (const QJsonValue& val : updated) {
                QJsonObject emoteData = val.toObject()["value"].toObject();
                Emote emote = parseEmote(emoteData);
                emit emoteUpdated(channelId, emote);
            }
        }
    }
}
