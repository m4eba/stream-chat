#include "badge_cache.h"
#include "core/logging.h"
#include "curl_multi_handler.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>

const QString BadgeCache::PROXY_URL = "http://localhost:8688";

BadgeCache* BadgeCache::s_instance = nullptr;

BadgeCache* BadgeCache::instance()
{
    if (!s_instance) {
        s_instance = new BadgeCache();
    }
    return s_instance;
}

BadgeCache::BadgeCache(QObject* parent)
    : QObject(parent)
{
}

QUrl BadgeCache::getBadgeUrl(const QString& badgeId, const QString& channelId) const
{
    QMutexLocker locker(&m_mutex);

    // Try channel-specific badge first
    if (!channelId.isEmpty() && m_channelBadges.contains(channelId)) {
        const auto& channelMap = m_channelBadges[channelId];
        if (channelMap.contains(badgeId)) {
            return channelMap[badgeId];
        }
    }

    // Fall back to global badge
    if (m_globalBadges.contains(badgeId)) {
        return m_globalBadges[badgeId];
    }

    return QUrl();
}

bool BadgeCache::hasGlobalBadges() const
{
    QMutexLocker locker(&m_mutex);
    return !m_globalBadges.isEmpty();
}

bool BadgeCache::hasChannelBadges(const QString& channelId) const
{
    QMutexLocker locker(&m_mutex);
    return m_channelBadges.contains(channelId);
}

void BadgeCache::loadGlobalBadges()
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_globalBadgesLoading || !m_globalBadges.isEmpty()) {
            qCDebug(lcImage) << "[BadgeCache] loadGlobalBadges: already loading or loaded";
            return;
        }
        m_globalBadgesLoading = true;
    }

    QString url = PROXY_URL + "/twitch/badges/global";
    qCDebug(lcImage) << "[BadgeCache] loadGlobalBadges: fetching from proxy";

    CurlMultiHandler::instance()->get(url, [this](CURLcode result, const std::string& response) {
        {
            QMutexLocker locker(&m_mutex);
            m_globalBadgesLoading = false;
        }

        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qWarning() << "Failed to load global badges:" << error;
            emit errorOccurred(error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        QJsonObject badges = doc.object();

        {
            QMutexLocker locker(&m_mutex);
            for (auto it = badges.begin(); it != badges.end(); ++it) {
                m_globalBadges[it.key()] = QUrl(it.value().toString());
            }
        }

        qCDebug(lcImage) << "Loaded" << badges.size() << "global badges from proxy";
        emit globalBadgesLoaded();
    });
}

void BadgeCache::loadChannelBadges(const QString& channelId)
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_channelBadgesLoading.contains(channelId) || m_channelBadges.contains(channelId)) {
            qCDebug(lcImage) << "[BadgeCache] loadChannelBadges: already loading or loaded for" << channelId;
            return;
        }
        m_channelBadgesLoading.insert(channelId);
    }

    QString url = PROXY_URL + "/twitch/badges/channel/" + channelId;
    qCDebug(lcImage) << "[BadgeCache] loadChannelBadges: fetching for channel" << channelId;

    CurlMultiHandler::instance()->get(url, [this, channelId](CURLcode result, const std::string& response) {
        {
            QMutexLocker locker(&m_mutex);
            m_channelBadgesLoading.remove(channelId);
        }

        if (result != CURLE_OK) {
            QString error = QString::fromStdString(curl_easy_strerror(result));
            qWarning() << "Failed to load channel badges for" << channelId << ":" << error;
            emit errorOccurred(error);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
        QJsonObject badges = doc.object();

        {
            QMutexLocker locker(&m_mutex);
            QHash<QString, QUrl> channelMap;
            for (auto it = badges.begin(); it != badges.end(); ++it) {
                channelMap[it.key()] = QUrl(it.value().toString());
            }
            m_channelBadges[channelId] = channelMap;
        }

        qCDebug(lcImage) << "Loaded" << badges.size() << "channel badges for" << channelId << "from proxy";
        emit channelBadgesLoaded(channelId);
    });
}
