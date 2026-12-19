#ifndef CHANNEL_H
#define CHANNEL_H

#include <QString>
#include <QUrl>
#include <QSharedPointer>
#include "platform_type.h"

class Channel {
public:
    Channel() = default;
    Channel(const QString& id,
            const QString& name,
            const QString& displayName,
            PlatformType platform);

    QString id() const { return m_id; }
    QString name() const { return m_name; }
    QString displayName() const { return m_displayName; }
    PlatformType platform() const { return m_platform; }

    bool isLive() const { return m_isLive; }
    int viewerCount() const { return m_viewerCount; }
    QString gameName() const { return m_gameName; }
    QString streamTitle() const { return m_streamTitle; }
    QUrl profileImageUrl() const { return m_profileImageUrl; }
    bool isFavorite() const { return m_isFavorite; }

    void setLive(bool live) { m_isLive = live; }
    void setViewerCount(int count) { m_viewerCount = count; }
    void setGameName(const QString& game) { m_gameName = game; }
    void setStreamTitle(const QString& title) { m_streamTitle = title; }
    void setProfileImageUrl(const QUrl& url) { m_profileImageUrl = url; }
    void setFavorite(bool favorite) { m_isFavorite = favorite; }
    void setId(const QString& id) { m_id = id; }

    // What is played, see ConnectionKey::view
    QString view() const { return m_view; }
    void setView(const QString& view) { m_view = view; }

    bool isValid() const { return !m_id.isEmpty(); }

    bool operator==(const Channel& other) const {
        return m_id == other.m_id && m_platform == other.m_platform;
    }

private:
    QString m_id;
    QString m_name;
    QString m_displayName;
    PlatformType m_platform = PlatformType::Twitch;

    bool m_isLive = false;
    int m_viewerCount = 0;
    QString m_gameName;
    QString m_streamTitle;
    QUrl m_profileImageUrl;
    bool m_isFavorite = false;
    QString m_view;
};

using ChannelPtr = QSharedPointer<Channel>;

#endif // CHANNEL_H
