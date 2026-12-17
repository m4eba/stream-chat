#include "live_status_service.h"
#include "channel_store.h"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

// Same client ID used by video player - works for unauthenticated GraphQL
const QString LiveStatusService::TWITCH_CLIENT_ID = QStringLiteral("kimne78kx3ncx6brgo4mv6wki5h1ko");

LiveStatusService* LiveStatusService::instance()
{
    static LiveStatusService* s_instance = new LiveStatusService();
    return s_instance;
}

LiveStatusService::LiveStatusService(QObject* parent)
    : QObject(parent)
    , m_pollTimer(new QTimer(this))
    , m_networkManager(new QNetworkAccessManager(this))
{
    connect(m_pollTimer, &QTimer::timeout, this, &LiveStatusService::refreshNow);
}

void LiveStatusService::start()
{
    if (!m_pollTimer->isActive()) {
        qDebug() << "[LiveStatusService] Starting with interval:" << m_pollingInterval << "ms";
        m_pollTimer->start(m_pollingInterval);
        // Do initial poll
        refreshNow();
    }
}

void LiveStatusService::stop()
{
    m_pollTimer->stop();
}

void LiveStatusService::setPollingInterval(int msec)
{
    m_pollingInterval = msec;
    if (m_pollTimer->isActive()) {
        m_pollTimer->setInterval(msec);
    }
}

void LiveStatusService::refreshNow()
{
    pollTwitchStreams();
    pollKickStreams();
}

void LiveStatusService::pollTwitchStreams()
{
    // Get all Twitch channels from ChannelStore
    const auto& channels = ChannelStore::instance()->channels();
    QStringList twitchLogins;

    for (const auto& ch : channels) {
        if (ch.key.platform == PlatformType::Twitch) {
            // Use the channel name (login) for the query
            QString login = ch.name.isEmpty() ? ch.key.channelId : ch.name;
            twitchLogins.append(login.toLower());
        }
    }

    qDebug() << "[LiveStatusService] Polling Twitch for:" << twitchLogins;

    if (twitchLogins.isEmpty()) {
        qDebug() << "[LiveStatusService] No Twitch channels to poll";
        return;
    }

    // Use Twitch GraphQL to check stream status (no OAuth required)
    QUrl url("https://gql.twitch.tv/gql");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Client-Id", TWITCH_CLIENT_ID.toUtf8());
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");

    // Build GraphQL query for multiple users using inline query (more reliable than persisted queries)
    QJsonArray operations;
    for (const QString& login : twitchLogins) {
        QJsonObject op;
        // Use inline query - doesn't depend on hash that can change
        QString query = QString(R"(
            query {
                user(login: "%1") {
                    login
                    stream {
                        id
                        viewersCount
                        game {
                            displayName
                        }
                        title
                    }
                }
            }
        )").arg(login);
        op["query"] = query;

        operations.append(op);
    }

    QNetworkReply* reply = m_networkManager->post(request, QJsonDocument(operations).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply, twitchLogins]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "[LiveStatusService] Twitch poll error:" << reply->errorString();
            qWarning() << "[LiveStatusService] HTTP status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            return;
        }

        QByteArray responseData = reply->readAll();
        qDebug() << "[LiveStatusService] Got response, size:" << responseData.size() << "bytes";

        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(responseData, &parseError);

        if (parseError.error != QJsonParseError::NoError) {
            qWarning() << "[LiveStatusService] JSON parse error:" << parseError.errorString();
            qDebug() << "[LiveStatusService] Response:" << responseData.left(500);
            return;
        }

        // Response successfully parsed

        QJsonArray results = doc.array();
        qDebug() << "[LiveStatusService] Parsed" << results.size() << "results";

        for (int i = 0; i < results.size() && i < twitchLogins.size(); ++i) {
            QJsonObject result = results[i].toObject();
            QJsonObject data = result["data"].toObject();
            QJsonObject user = data["user"].toObject();

            qDebug() << "[LiveStatusService] Result" << i << "- user:" << user.keys();

            if (user.isEmpty()) {
                qDebug() << "[LiveStatusService] User empty for" << twitchLogins[i];
                continue;
            }

            QString login = twitchLogins[i];
            QJsonObject stream = user["stream"].toObject();
            bool isLive = !stream.isEmpty();
            qDebug() << "[LiveStatusService]" << login << "isLive:" << isLive;
            int viewerCount = stream["viewersCount"].toInt();
            QString gameName = stream["game"].toObject()["displayName"].toString();
            QString streamTitle = stream["title"].toString();

            // Find channel key and update status
            const auto& channels = ChannelStore::instance()->channels();
            for (const auto& ch : channels) {
                if (ch.key.platform == PlatformType::Twitch) {
                    QString chLogin = ch.name.isEmpty() ? ch.key.channelId : ch.name;
                    if (chLogin.toLower() == login) {
                        ChannelStore::instance()->setLiveStatus(ch.key, isLive, viewerCount, gameName, streamTitle);
                        break;
                    }
                }
            }
        }

        emit liveStatusUpdated();
    });
}

void LiveStatusService::pollKickStreams()
{
    // Get all Kick channels from ChannelStore
    const auto& channels = ChannelStore::instance()->channels();
    QStringList kickSlugs;

    for (const auto& ch : channels) {
        if (ch.key.platform == PlatformType::Kick) {
            QString slug = ch.name.isEmpty() ? ch.key.channelId : ch.name;
            kickSlugs.append(slug.toLower());
        }
    }

    if (kickSlugs.isEmpty()) {
        return;
    }

    // Poll each Kick channel individually (Kick doesn't have batch API)
    for (const QString& slug : kickSlugs) {
        QUrl url(QString("https://kick.com/api/v2/channels/%1").arg(slug));
        QNetworkRequest request(url);
        request.setRawHeader("Accept", "application/json");

        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, slug]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject obj = doc.object();

            bool isLive = obj["livestream"].toObject()["is_live"].toBool();
            int viewerCount = obj["livestream"].toObject()["viewer_count"].toInt();
            QString gameName = obj["livestream"].toObject()["categories"].toArray().first().toObject()["name"].toString();
            QString streamTitle = obj["livestream"].toObject()["session_title"].toString();

            // Find channel key and update status
            const auto& channels = ChannelStore::instance()->channels();
            for (const auto& ch : channels) {
                if (ch.key.platform == PlatformType::Kick) {
                    QString chSlug = ch.name.isEmpty() ? ch.key.channelId : ch.name;
                    if (chSlug.toLower() == slug) {
                        ChannelStore::instance()->setLiveStatus(ch.key, isLive, viewerCount, gameName, streamTitle);
                        break;
                    }
                }
            }

            emit liveStatusUpdated();
        });
    }
}
