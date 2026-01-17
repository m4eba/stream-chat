#ifndef EMOTE_USAGE_DAO_H
#define EMOTE_USAGE_DAO_H

#include <QObject>
#include <QList>
#include <QString>
#include "core/models/emote.h"

struct EmoteUsage {
    QString emoteCode;
    QString emoteId;
    QString channelId;
    int accountId = 0;
    EmoteProvider provider;
    int useCount = 0;
    qint64 lastUsedAt = 0;
};

struct EmoteFavorite {
    QString emoteCode;
    QString emoteId;
    EmoteProvider provider;
    int sortOrder = 0;
    qint64 createdAt = 0;
};

class EmoteUsageDao : public QObject {
    Q_OBJECT

public:
    explicit EmoteUsageDao(QObject* parent = nullptr);

    // Usage tracking (per channel + account)
    void recordUsage(const QString& emoteCode, const QString& emoteId,
                     EmoteProvider provider, const QString& channelId, int accountId);
    QList<EmoteUsage> getMostUsed(const QString& channelId, int accountId, int limit = 12);
    QList<EmoteUsage> getRecent(const QString& channelId, int accountId, int limit = 12);

    // Favorites (global)
    bool addFavorite(const QString& emoteCode, const QString& emoteId, EmoteProvider provider);
    bool removeFavorite(const QString& emoteCode, EmoteProvider provider);
    bool isFavorite(const QString& emoteCode, EmoteProvider provider) const;
    QList<EmoteFavorite> getFavorites();
    bool reorderFavorite(const QString& emoteCode, EmoteProvider provider, int newOrder);

    // Cleanup
    void pruneOldUsage(int daysToKeep = 30);
};

#endif // EMOTE_USAGE_DAO_H
