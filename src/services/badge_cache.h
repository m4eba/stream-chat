#ifndef BADGE_CACHE_H
#define BADGE_CACHE_H

#include <QObject>
#include <QHash>
#include <QSet>
#include <QUrl>
#include <QMutex>

class BadgeCache : public QObject {
    Q_OBJECT

public:
    static BadgeCache* instance();

    // Get badge URL for a badge identifier (e.g., "subscriber/12" or "moderator/1")
    QUrl getBadgeUrl(const QString& badgeId, const QString& channelId = QString()) const;

    // Load badges
    void loadGlobalBadges();
    void loadChannelBadges(const QString& channelId);

    bool hasGlobalBadges() const;
    bool hasChannelBadges(const QString& channelId) const;

signals:
    void globalBadgesLoaded();
    void channelBadgesLoaded(const QString& channelId);
    void errorOccurred(const QString& error);

private:
    explicit BadgeCache(QObject* parent = nullptr);

    static BadgeCache* s_instance;

    // Badge maps: badgeId -> URL
    QHash<QString, QUrl> m_globalBadges;
    QHash<QString, QHash<QString, QUrl>> m_channelBadges;

    bool m_globalBadgesLoading = false;
    QSet<QString> m_channelBadgesLoading;

    mutable QMutex m_mutex;

    static const QString PROXY_URL;
};

#endif // BADGE_CACHE_H
