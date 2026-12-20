#include "twitch_video_api.h"
#include "core/logging.h"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <QRegularExpression>

const QString TwitchVideoApi::CLIENT_ID = QStringLiteral("kimne78kx3ncx6brgo4mv6wki5h1ko");
const QString TwitchVideoApi::GQL_URL = QStringLiteral("https://gql.twitch.tv/gql");
const QString TwitchVideoApi::USHER_URL = QStringLiteral("https://usher.ttvnw.net");

TwitchVideoApi::TwitchVideoApi(QObject* parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

void TwitchVideoApi::setOAuthVideoToken(const QString& token)
{
    m_oauthVideoToken = token;
}

void TwitchVideoApi::getStreamPlaylist(const QString& channelName)
{
    qCDebug(lcPlayer) << "[TwitchVideoApi] getStreamPlaylist called for:" << channelName;
    requestAccessToken(channelName.toLower(), false);
}

void TwitchVideoApi::getVodPlaylist(const QString& vodId)
{
    requestAccessToken(vodId, true);
}

void TwitchVideoApi::requestAccessToken(const QString& id, bool isVod)
{
    QUrl url(GQL_URL);
    QNetworkRequest request{url};
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Client-Id", CLIENT_ID.toUtf8());

    // Add OAuth token if available (for ad-free viewing)
    if (!m_oauthVideoToken.isEmpty()) {
        request.setRawHeader("Authorization", QString("OAuth %1").arg(m_oauthVideoToken).toUtf8());
    }

    // GraphQL query for PlaybackAccessToken
    QJsonObject variables;
    variables["isLive"] = !isVod;
    variables["login"] = isVod ? "" : id;
    variables["isVod"] = isVod;
    variables["vodID"] = isVod ? id : "";
    variables["playerType"] = "embed";

    QJsonObject extensions;
    QJsonObject persistedQuery;
    persistedQuery["version"] = 1;
    persistedQuery["sha256Hash"] = "0828119ded1c13477966434e15800ff57ddacf13ba1911c129dc2200705b0712";
    extensions["persistedQuery"] = persistedQuery;

    QJsonObject payload;
    payload["operationName"] = "PlaybackAccessToken";
    payload["variables"] = variables;
    payload["extensions"] = extensions;

    QNetworkReply* reply = m_networkManager->post(request, QJsonDocument(payload).toJson());

    connect(reply, &QNetworkReply::finished, this, [this, reply, isVod, id]() {
        onAccessTokenReceived(reply, isVod, id);
    });
}

void TwitchVideoApi::onAccessTokenReceived(QNetworkReply* reply, bool isVod, const QString& id)
{
    reply->deleteLater();
    qCDebug(lcPlayer) << "[TwitchVideoApi] onAccessTokenReceived for:" << id;

    if (reply->error() != QNetworkReply::NoError) {
        qCDebug(lcPlayer) << "[TwitchVideoApi] Error:" << reply->errorString();
        emit errorOccurred(QString("Failed to get access token: %1").arg(reply->errorString()));
        return;
    }

    QByteArray data = reply->readAll();
    qCDebug(lcPlayer) << "[TwitchVideoApi] Response size:" << data.size() << "bytes";
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject root = doc.object();

    if (root.contains("errors")) {
        qCDebug(lcPlayer) << "[TwitchVideoApi] GraphQL errors in response";
        emit errorOccurred("GraphQL error: " + QJsonDocument(root["errors"].toArray()).toJson());
        return;
    }

    QJsonObject dataObj = root["data"].toObject();
    QString tokenKey = isVod ? "videoPlaybackAccessToken" : "streamPlaybackAccessToken";
    QJsonObject tokenObj = dataObj[tokenKey].toObject();

    if (tokenObj.isEmpty()) {
        qCDebug(lcPlayer) << "[TwitchVideoApi] Token object is empty - stream offline?";
        emit errorOccurred(isVod ? "VOD not found" : "Stream not found or offline");
        return;
    }

    QString token = tokenObj["value"].toString();
    QString signature = tokenObj["signature"].toString();
    qCDebug(lcPlayer) << "[TwitchVideoApi] Got token, requesting playlist";

    requestPlaylist(id, isVod, token, signature);
}

void TwitchVideoApi::requestPlaylist(const QString& id, bool isVod, const QString& token, const QString& signature)
{
    // Construct USHER URL
    QString path = isVod ? QString("/vod/%1.m3u8").arg(id)
                         : QString("/api/channel/hls/%1.m3u8").arg(id);

    QUrl url(USHER_URL + path);
    QUrlQuery query;
    query.addQueryItem("client_id", CLIENT_ID);
    query.addQueryItem("token", token);
    query.addQueryItem("sig", signature);
    query.addQueryItem("allow_source", "true");
    query.addQueryItem("allow_audio_only", "true");
    query.addQueryItem("player_backend", "mediaplayer");
    query.addQueryItem("playlist_include_framerate", "true");
    query.addQueryItem("reassignments_supported", "true");
    query.addQueryItem("supported_codecs", "h264");
    url.setQuery(query);

    QNetworkRequest request(url);
    // Set headers required by Twitch USHER API
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36");
    request.setRawHeader("Accept", "*/*");
    request.setRawHeader("Origin", "https://www.twitch.tv");
    request.setRawHeader("Referer", "https://www.twitch.tv/");

    qCDebug(lcPlayer) << "[TwitchVideoApi] Requesting playlist from:" << url.toString().left(100) << "...";
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, isVod, id]() {
        onPlaylistReceived(reply, isVod, id);
    });
}

void TwitchVideoApi::onPlaylistReceived(QNetworkReply* reply, bool isVod, const QString& id)
{
    reply->deleteLater();
    qCDebug(lcPlayer) << "[TwitchVideoApi] onPlaylistReceived for:" << id;

    if (reply->error() != QNetworkReply::NoError) {
        qCDebug(lcPlayer) << "[TwitchVideoApi] Playlist error:" << reply->errorString();
        // Offline channels still get a token; only the playlist is missing
        if (!isVod && reply->error() == QNetworkReply::ContentNotFoundError) {
            emit errorOccurred("Stream is offline");
            return;
        }
        if (isVod && reply->error() == QNetworkReply::ContentAccessDenied)
            return emit errorOccurred("Only subscribers can watch this VOD");
        emit errorOccurred(QString("Failed to get playlist: %1").arg(reply->errorString()));
        return;
    }

    QString content = QString::fromUtf8(reply->readAll());
    qCDebug(lcPlayer) << "[TwitchVideoApi] Playlist content length:" << content.length();
    QList<StreamQuality> qualities = parseM3u8Playlist(content);
    qCDebug(lcPlayer) << "[TwitchVideoApi] Parsed" << qualities.size() << "quality options";

    if (qualities.isEmpty()) {
        qCDebug(lcPlayer) << "[TwitchVideoApi] No qualities found in playlist";
        emit errorOccurred("Failed to parse playlist");
        return;
    }

    if (isVod) {
        emit vodPlaylistReceived(id, qualities);
    } else {
        qCDebug(lcPlayer) << "[TwitchVideoApi] Emitting streamPlaylistReceived";
        emit streamPlaylistReceived(id, qualities);
    }
}

QList<StreamQuality> TwitchVideoApi::parseM3u8Playlist(const QString& content)
{
    QList<StreamQuality> qualities;
    QStringList lines = content.split('\n');

    // Regular expressions for parsing EXT-X-STREAM-INF
    QRegularExpression bandwidthRe("BANDWIDTH=(\\d+)");
    QRegularExpression resolutionRe("RESOLUTION=(\\d+x\\d+)");
    QRegularExpression codecsRe("CODECS=\"([^\"]+)\"");
    QRegularExpression frameRateRe("FRAME-RATE=([\\d.]+)");
    QRegularExpression videoRe("VIDEO=\"([^\"]+)\"");

    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();

        if (line.startsWith("#EXT-X-STREAM-INF:")) {
            StreamQuality quality;

            // Parse attributes
            QRegularExpressionMatch match;

            match = bandwidthRe.match(line);
            if (match.hasMatch()) {
                quality.bandwidth = match.captured(1).toInt();
            }

            match = resolutionRe.match(line);
            if (match.hasMatch()) {
                quality.resolution = match.captured(1);
            }

            match = codecsRe.match(line);
            if (match.hasMatch()) {
                quality.codecs = match.captured(1);
            }

            match = frameRateRe.match(line);
            if (match.hasMatch()) {
                quality.frameRate = match.captured(1).toDouble();
            }

            // Construct quality name
            match = videoRe.match(line);
            if (match.hasMatch()) {
                quality.quality = match.captured(1);
            } else if (!quality.resolution.isEmpty()) {
                // Fallback: construct from resolution and framerate
                QStringList resParts = quality.resolution.split('x');
                if (resParts.size() == 2) {
                    int height = resParts[1].toInt();
                    quality.quality = QString("%1p").arg(height);
                    if (quality.frameRate >= 50) {
                        quality.quality += QString("%1").arg(qRound(quality.frameRate));
                    }
                }
            }

            // Next line should be the URL
            if (i + 1 < lines.size()) {
                QString urlLine = lines[i + 1].trimmed();
                if (!urlLine.isEmpty() && !urlLine.startsWith("#")) {
                    quality.url = urlLine;
                    qualities.append(quality);
                }
            }
        }
    }

    // Sort by bandwidth (highest first)
    std::sort(qualities.begin(), qualities.end(), [](const StreamQuality& a, const StreamQuality& b) {
        return a.bandwidth > b.bandwidth;
    });

    // Mark highest quality as "source"
    if (!qualities.isEmpty() && !qualities[0].quality.contains("source", Qt::CaseInsensitive)) {
        qualities[0].quality += " (source)";
    }

    return qualities;
}
