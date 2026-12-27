#include "kick_emote_provider.h"
#include "core/logging.h"
#include "core/network_urls.h"
#include "services/http_handler.h"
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
    // Use the direct Kick endpoint with browser impersonation to bypass Cloudflare
    // channelId for Kick is the channel slug/name
    QString url = kickWebBaseUrl() + "/emotes/" + channelId;
    qCDebug(lcEmotes) << "Kick: Fetching channel emotes from" << url;

    HttpHandler::instance()->getImpersonated(url, this, [this, channelId](HttpHandler::Result result, const QByteArray& response) {
        if (result != HttpHandler::Result::Success) {
            qCDebug(lcEmotes) << "Kick: Channel emotes ERROR";
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(response);
        if (doc.isNull()) {
            qCDebug(lcEmotes) << "Kick: Failed to parse emotes JSON";
            emit channelEmotesLoaded(channelId, QList<Emote>());
            return;
        }

        QList<Emote> emotes;
        for (const auto& section : parseSections(doc)) emotes += section.emotes;
        qCDebug(lcEmotes) << "Kick: Loaded" << emotes.size() << "channel emotes for" << channelId;
        emit channelEmotesLoaded(channelId, emotes);
    });
}

void KickEmoteProvider::fetchUserEmotes(const QString& sessionToken)
{
    // Kick adds the user's emotes to those of any channel. This one has none itself
    const QString url = kickWebBaseUrl() + "/emotes/kick";
    HttpHandler::instance()->getImpersonatedAs(sessionToken, url, this,
        [this, sessionToken](HttpHandler::Result result, const QByteArray& response) {
        const auto document = QJsonDocument::fromJson(response);
        if (result != HttpHandler::Result::Success || !document.isArray()) {
            qCWarning(lcEmotes) << "Kick: Failed to load the account's emotes";
            emit userEmotesFailed(sessionToken, false);
            return;
        }

        QList<EmoteSection> sections = parseSections(document);
        sections.removeIf([this](const EmoteSection& section) {
            return section.emotes.isEmpty() || isGlobal(section.emotes.first());
        });
        if (sections.isEmpty()) checkSession(sessionToken);
        else emit userEmotesLoaded(sessionToken, sections);
    });
}

// Kick answers an expired login like nobody's, so having no emotes may mean either
void KickEmoteProvider::checkSession(const QString& sessionToken)
{
    HttpHandler::instance()->getImpersonatedAs(sessionToken, kickWebBaseUrl() + "/api/v1/user", this,
        [this, sessionToken](HttpHandler::Result result, const QByteArray& response) {
        const auto document = QJsonDocument::fromJson(response);
        if (result != HttpHandler::Result::Success || !document.isObject())
            emit userEmotesFailed(sessionToken, false);
        else if (document.object().isEmpty())
            emit userEmotesFailed(sessionToken, true);
        else
            emit userEmotesLoaded(sessionToken, {});
    });
}

QList<EmoteSection> KickEmoteProvider::parseSections(const QJsonDocument& doc)
{
    QList<EmoteSection> sections;

    if (!doc.isArray()) {
        qCDebug(lcEmotes) << "Kick: Expected array response";
        return sections;
    }

    for (const QJsonValue& sectionVal : doc.array()) {
        const QJsonObject section = sectionVal.toObject();
        const QString sectionId = section["id"].toString();  // A number for channels
        const bool isGlobalSection = sectionId == "Global" || sectionId == "Emoji";
        const QString username = section["user"].toObject()["username"].toString(section["slug"].toString());
        EmoteSection parsed{username.isEmpty() ? section["name"].toString() : username, {}};

        for (const QJsonValue& emoteVal : section["emotes"].toArray()) {
            QJsonObject obj = emoteVal.toObject();

            QString id = QString::number(obj["id"].toInt());
            QString code = obj["name"].toString();

            if (id.isEmpty() || id == "0" || code.isEmpty()) {
                continue;
            }
            if (isGlobalSection) m_globalIds.insert(id);
            if (obj["subscribers_only"].toBool()) m_subscriberOnlyIds.insert(id);

            // Kick emote URLs: https://files.kick.com/emotes/{id}/fullsize
            QUrl url(QString("https://files.kick.com/emotes/%1/fullsize").arg(id));

            // Kick emotes can be animated but there's no flag in the API
            // ImageCache will auto-detect animations
            parsed.emotes.append(Emote(id, code, EmoteProvider::Kick, url, url, url, false, false));
        }
        sections.append(parsed);
    }

    return sections;
}
