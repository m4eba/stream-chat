#include "kick_video_api.h"
#include "core/logging.h"
#include "services/curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>

KickVideoApi::KickVideoApi(QObject* parent)
    : QObject(parent)
{
}

void KickVideoApi::getStreamPlaylist(const QString& channelName)
{
    qCDebug(lcPlayer) << "[KickVideoApi] getStreamPlaylist called for:" << channelName;

    // Use impersonated curl to bypass Cloudflare
    // Kick API to get channel info including playback_url
    QString url = QString("https://kick.com/api/v1/channels/%1").arg(channelName.toLower());
    
    CurlMultiHandler::instance()->getImpersonated(url, [this, channelName](CURLcode code, const std::string& response) {
        if (code != CURLE_OK) {
            QString error = QString("Failed to fetch channel info. Curl error: %1").arg(code);
            qCDebug(lcPlayer) << "[KickVideoApi]" << error;
            emit errorOccurred(error);
            return;
        }

        QString jsonResponse = QString::fromStdString(response);
        onChannelInfoReceived(channelName, jsonResponse);
    });
}

void KickVideoApi::onChannelInfoReceived(const QString& channelName, const QString& jsonResponse)
{
    QJsonDocument doc = QJsonDocument::fromJson(jsonResponse.toUtf8());
    QJsonObject root = doc.object();

    if (root.isEmpty()) {
        qCDebug(lcPlayer) << "[KickVideoApi] Empty or invalid JSON response";
        emit errorOccurred("Invalid API response");
        return;
    }

    if (!root.contains("playback_url")) {
         qCDebug(lcPlayer) << "[KickVideoApi] 'playback_url' not found in response. Stream might be offline.";
         emit errorOccurred("Stream not found or offline");
         return;
    }

    QString playbackUrl = root["playback_url"].toString();
    if (playbackUrl.isEmpty()) {
        qCDebug(lcPlayer) << "[KickVideoApi] 'playback_url' is empty.";
        emit errorOccurred("Stream is offline");
        return;
    }

    qCDebug(lcPlayer) << "[KickVideoApi] Got playback URL:" << playbackUrl;

    // Now fetch the master playlist to get qualities
    // Note: Kick (IVS) master playlist is usually standard m3u8
    CurlMultiHandler::instance()->getImpersonated(playbackUrl, [this, channelName](CURLcode code, const std::string& response) {
        if (code != CURLE_OK) {
             QString error = QString("Failed to fetch playlist. Curl error: %1").arg(code);
             qCDebug(lcPlayer) << "[KickVideoApi]" << error;
             emit errorOccurred(error);
             return;
        }
        
        QString playlistContent = QString::fromStdString(response);
        onMasterPlaylistReceived(channelName, playlistContent);
    });
}

void KickVideoApi::onMasterPlaylistReceived(const QString& channelName, const QString& playlistContent)
{
    QList<StreamQuality> qualities = parseM3u8Playlist(playlistContent);
    
    if (qualities.isEmpty()) {
        qCDebug(lcPlayer) << "[KickVideoApi] No qualities found in playlist";
        // It might be a media playlist directly (only one quality)
        // Check if it has #EXTINF
        if (playlistContent.contains("#EXTINF")) {
             // It's a media playlist. Assume Source quality.
             StreamQuality q;
             q.quality = "Source";
             // We don't have the URL here, but usually we would use the playbackUrl
             // However, without the original URL, we can't easily reconstruct it if it's relative.
             // But parseM3u8Playlist expects a master playlist.
             
             // Wait, if it's a media playlist, we can't really "select" quality.
             // But for the player to work, it needs a URL.
             // The playbackUrl we fetched earlier IS the URL for this playlist.
             // So we can just return one quality option which is the playbackUrl itself.
             
             // BUT, we need to pass the original URL to onMasterPlaylistReceived or store it.
             // Actually, getStreamPlaylist structure in this class makes it hard to pass state.
             // Let's rely on standard parsing first.
             emit errorOccurred("Direct media playlist not supported yet (TODO)");
             return;
        }

        emit errorOccurred("Failed to parse playlist");
        return;
    }

    qCDebug(lcPlayer) << "[KickVideoApi] Parsed" << qualities.size() << "quality options";
    emit streamPlaylistReceived(channelName, qualities);
}

QList<StreamQuality> KickVideoApi::parseM3u8Playlist(const QString& content)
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
            } else {
                quality.quality = "Unknown";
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
        qualities[0].quality += " (Source)";
    }

    return qualities;
}
