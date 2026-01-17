#include "kick_emote_provider.h"
#include "core/logging.h"
#include "services/curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

KickEmoteProvider::KickEmoteProvider(QObject* parent)
    : EmoteProviderInterface(parent)
{
}

void KickEmoteProvider::fetchGlobalEmotes()
{
    // Kick doesn't have a separate global emotes endpoint
    // Just emit empty list - channel emotes are what matter
    qCDebug(lcEmotes) << "Kick: No global emotes endpoint, emitting empty";
    emit globalEmotesLoaded(QList<Emote>());
}

void KickEmoteProvider::fetchChannelEmotes(const QString& channelId)
{
    // Use the direct Kick endpoint with curl-impersonate to bypass Cloudflare
    // channelId for Kick is the channel slug/name
    QString url = QString("https://kick.com/emotes/%1").arg(channelId);
    qCDebug(lcEmotes) << "Kick: Fetching channel emotes from" << url;

    CurlMultiHandler::instance()->getImpersonated(url, [this, channelId](CURLcode result, const std::string& response) {
        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qCDebug(lcEmotes) << "Kick: Channel emotes ERROR:" << error;
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        if (doc.isNull()) {
            qCDebug(lcEmotes) << "Kick: Failed to parse emotes JSON";
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QList<Emote> emotes = parseEmotes(doc);
        qCDebug(lcEmotes) << "Kick: Loaded" << emotes.size() << "channel emotes for" << channelId;
        emit channelEmotesLoaded(channelId, emotes);
    });
}

QList<Emote> KickEmoteProvider::parseEmotes(const QJsonDocument& doc)
{
    QList<Emote> emotes;

    if (!doc.isArray()) {
        qCDebug(lcEmotes) << "Kick: Expected array response";
        return emotes;
    }

    QJsonArray sections = doc.array();

    for (const QJsonValue& sectionVal : sections) {
        QJsonObject section = sectionVal.toObject();
        QJsonArray sectionEmotes = section["emotes"].toArray();

        for (const QJsonValue& emoteVal : sectionEmotes) {
            QJsonObject obj = emoteVal.toObject();

            QString id = QString::number(obj["id"].toInt());
            QString code = obj["name"].toString();

            if (id.isEmpty() || id == "0" || code.isEmpty()) {
                continue;
            }

            // Kick emote URLs: https://files.kick.com/emotes/{id}/fullsize
            QString baseUrl = QString("https://files.kick.com/emotes/%1/fullsize").arg(id);
            QUrl url(baseUrl);

            // Kick emotes can be animated but there's no flag in the API
            // ImageCache will auto-detect animations
            emotes.append(Emote(id, code, EmoteProvider::Kick, url, url, url, false, false));
        }
    }

    return emotes;
}
