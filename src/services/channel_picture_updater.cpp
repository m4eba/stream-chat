#include "channel_picture_updater.h"
#include "channel_store.h"
#include "http_handler.h"
#include "core/network_urls.h"
#include "core/shared_network.h"
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

static constexpr int REFRESH_INTERVAL = 60 * 60 * 1000;
static constexpr int KICK_REQUEST_GAP = 500;  // Don't hit Kick with all channels at once

ChannelPictureUpdater::ChannelPictureUpdater(QObject* parent, const QString& kickApiUrl)
    : QObject(parent)
    , m_kickApiUrl(kickApiUrl)
{
    connect(&m_timer, &QTimer::timeout, this, &ChannelPictureUpdater::refresh);
    m_timer.start(REFRESH_INTERVAL);
}

void ChannelPictureUpdater::refresh()
{
    int kickDelay = 0;
    for (const SidebarChannel& channel : ChannelStore::instance()->channels()) {
        const QString name = channel.name.toLower();
        if (name.isEmpty()) continue;

        if (channel.key.platform == PlatformType::Twitch) {
            fetchTwitch(channel.key, name);
        } else if (channel.key.platform == PlatformType::Kick) {
            QTimer::singleShot(kickDelay, this, [this, key = channel.key, name]() { fetchKick(key, name); });
            kickDelay += KICK_REQUEST_GAP;
        }
    }
}

void ChannelPictureUpdater::fetchTwitch(const ChannelKey& key, const QString& login)
{
    QNetworkReply* reply = sharedNetworkManager()->get(QNetworkRequest{QUrl(apiProxyBaseUrl() + "/twitch/users/" + login)});
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, login]() {
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "Failed to fetch the picture of" << login << ":" << reply->errorString();
            return;
        }
        setPicture(key, QJsonDocument::fromJson(reply->readAll()).object()["profile_image_url"].toString());
    });
}

void ChannelPictureUpdater::fetchKick(const ChannelKey& key, const QString& slug)
{
    // Kick's public API has no channel pictures, only its web API does
    HttpHandler::instance()->getImpersonated(m_kickApiUrl + slug, this,
        [this, key, slug](HttpHandler::Result result, const QByteArray& response) {
            if (result != HttpHandler::Result::Success) {
                qWarning() << "Failed to fetch the picture of" << slug << "from Kick";
                return;
            }
            const QJsonObject user = QJsonDocument::fromJson(response).object()["user"].toObject();
            setPicture(key, user["profile_pic"].toString());
        });
}

void ChannelPictureUpdater::setPicture(const ChannelKey& key, const QString& url)
{
    if (url.isEmpty()) return;
    ChannelStore::instance()->setProfileImageUrl(key, QUrl(url));
    emit pictureFound(key, QUrl(url));
}
