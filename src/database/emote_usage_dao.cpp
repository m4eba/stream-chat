#include "emote_usage_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QDebug>

EmoteUsageDao::EmoteUsageDao(QObject* parent)
    : QObject(parent)
{
}

void EmoteUsageDao::recordUsage(const QString& emoteCode, const QString& emoteId,
                                 EmoteProvider provider, const QString& channelId, int accountId)
{
    QSqlQuery query(Database::instance()->db());

    // Try to update existing record
    query.prepare(R"(
        INSERT INTO emote_usage (emote_code, emote_id, provider, channel_id, account_id, use_count, last_used_at)
        VALUES (?, ?, ?, ?, ?, 1, ?)
        ON CONFLICT(emote_code, provider, channel_id, account_id)
        DO UPDATE SET use_count = use_count + 1, last_used_at = excluded.last_used_at
    )");
    query.addBindValue(emoteCode);
    query.addBindValue(emoteId);
    query.addBindValue(emoteProviderToString(provider));
    query.addBindValue(channelId);
    query.addBindValue(accountId);
    query.addBindValue(QDateTime::currentSecsSinceEpoch());

    if (!query.exec()) {
        qWarning() << "Failed to record emote usage:" << query.lastError().text();
    }
}

QList<EmoteUsage> EmoteUsageDao::getMostUsed(const QString& channelId, int accountId, int limit)
{
    QList<EmoteUsage> result;
    QSqlQuery query(Database::instance()->db());

    query.prepare(R"(
        SELECT emote_code, emote_id, provider, channel_id, account_id, use_count, last_used_at
        FROM emote_usage
        WHERE channel_id = ? AND account_id = ?
        ORDER BY use_count DESC, last_used_at DESC
        LIMIT ?
    )");
    query.addBindValue(channelId);
    query.addBindValue(accountId);
    query.addBindValue(limit);

    if (!query.exec()) {
        qWarning() << "Failed to get most used emotes:" << query.lastError().text();
        return result;
    }

    while (query.next()) {
        EmoteUsage usage;
        usage.emoteCode = query.value(0).toString();
        usage.emoteId = query.value(1).toString();
        usage.provider = emoteProviderFromString(query.value(2).toString());
        usage.channelId = query.value(3).toString();
        usage.accountId = query.value(4).toInt();
        usage.useCount = query.value(5).toInt();
        usage.lastUsedAt = query.value(6).toLongLong();
        result.append(usage);
    }

    return result;
}

QList<EmoteUsage> EmoteUsageDao::getRecent(const QString& channelId, int accountId, int limit)
{
    QList<EmoteUsage> result;
    QSqlQuery query(Database::instance()->db());

    query.prepare(R"(
        SELECT emote_code, emote_id, provider, channel_id, account_id, use_count, last_used_at
        FROM emote_usage
        WHERE channel_id = ? AND account_id = ?
        ORDER BY last_used_at DESC
        LIMIT ?
    )");
    query.addBindValue(channelId);
    query.addBindValue(accountId);
    query.addBindValue(limit);

    if (!query.exec()) {
        qWarning() << "Failed to get recent emotes:" << query.lastError().text();
        return result;
    }

    while (query.next()) {
        EmoteUsage usage;
        usage.emoteCode = query.value(0).toString();
        usage.emoteId = query.value(1).toString();
        usage.provider = emoteProviderFromString(query.value(2).toString());
        usage.channelId = query.value(3).toString();
        usage.accountId = query.value(4).toInt();
        usage.useCount = query.value(5).toInt();
        usage.lastUsedAt = query.value(6).toLongLong();
        result.append(usage);
    }

    return result;
}

bool EmoteUsageDao::addFavorite(const QString& emoteCode, const QString& emoteId, EmoteProvider provider)
{
    QSqlQuery query(Database::instance()->db());

    // Get next sort order
    query.prepare("SELECT COALESCE(MAX(sort_order), 0) + 1 FROM emote_favorites");
    query.exec();
    int sortOrder = query.next() ? query.value(0).toInt() : 1;

    query.prepare(R"(
        INSERT OR IGNORE INTO emote_favorites (emote_code, emote_id, provider, sort_order, created_at)
        VALUES (?, ?, ?, ?, ?)
    )");
    query.addBindValue(emoteCode);
    query.addBindValue(emoteId);
    query.addBindValue(emoteProviderToString(provider));
    query.addBindValue(sortOrder);
    query.addBindValue(QDateTime::currentSecsSinceEpoch());

    if (!query.exec()) {
        qWarning() << "Failed to add favorite:" << query.lastError().text();
        return false;
    }

    return query.numRowsAffected() > 0;
}

bool EmoteUsageDao::removeFavorite(const QString& emoteCode, EmoteProvider provider)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM emote_favorites WHERE emote_code = ? AND provider = ?");
    query.addBindValue(emoteCode);
    query.addBindValue(emoteProviderToString(provider));

    if (!query.exec()) {
        qWarning() << "Failed to remove favorite:" << query.lastError().text();
        return false;
    }

    return query.numRowsAffected() > 0;
}

bool EmoteUsageDao::isFavorite(const QString& emoteCode, EmoteProvider provider) const
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT 1 FROM emote_favorites WHERE emote_code = ? AND provider = ?");
    query.addBindValue(emoteCode);
    query.addBindValue(emoteProviderToString(provider));

    if (!query.exec()) {
        return false;
    }

    return query.next();
}

QList<EmoteFavorite> EmoteUsageDao::getFavorites()
{
    QList<EmoteFavorite> result;
    QSqlQuery query(Database::instance()->db());

    query.prepare(R"(
        SELECT emote_code, emote_id, provider, sort_order, created_at
        FROM emote_favorites
        ORDER BY sort_order ASC
    )");

    if (!query.exec()) {
        qWarning() << "Failed to get favorites:" << query.lastError().text();
        return result;
    }

    while (query.next()) {
        EmoteFavorite fav;
        fav.emoteCode = query.value(0).toString();
        fav.emoteId = query.value(1).toString();
        fav.provider = emoteProviderFromString(query.value(2).toString());
        fav.sortOrder = query.value(3).toInt();
        fav.createdAt = query.value(4).toLongLong();
        result.append(fav);
    }

    return result;
}

bool EmoteUsageDao::reorderFavorite(const QString& emoteCode, EmoteProvider provider, int newOrder)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE emote_favorites SET sort_order = ? WHERE emote_code = ? AND provider = ?");
    query.addBindValue(newOrder);
    query.addBindValue(emoteCode);
    query.addBindValue(emoteProviderToString(provider));

    if (!query.exec()) {
        qWarning() << "Failed to reorder favorite:" << query.lastError().text();
        return false;
    }

    return true;
}

void EmoteUsageDao::pruneOldUsage(int daysToKeep)
{
    QSqlQuery query(Database::instance()->db());

    qint64 cutoff = QDateTime::currentSecsSinceEpoch() - (daysToKeep * 24 * 60 * 60);

    query.prepare("DELETE FROM emote_usage WHERE last_used_at < ?");
    query.addBindValue(cutoff);

    if (!query.exec()) {
        qWarning() << "Failed to prune old usage:" << query.lastError().text();
    }
}
