#include "emote_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QDebug>

EmoteDao::EmoteDao(QObject* parent)
    : QObject(parent)
{
}

QList<Emote> EmoteDao::getGlobalEmotes(EmoteProvider provider)
{
    return getChannelEmotes(provider, QString());
}

QList<Emote> EmoteDao::getChannelEmotes(EmoteProvider provider, const QString& channelId)
{
    QList<Emote> emotes;
    QSqlQuery query(Database::instance()->db());

    if (channelId.isEmpty()) {
        query.prepare("SELECT emote_id, code, provider, url_1x, url_2x, url_4x, is_animated, is_zero_width "
                      "FROM emotes WHERE provider = ? AND (channel_id IS NULL OR channel_id = '')");
        query.addBindValue(emoteProviderToString(provider));
    } else {
        query.prepare("SELECT emote_id, code, provider, url_1x, url_2x, url_4x, is_animated, is_zero_width "
                      "FROM emotes WHERE provider = ? AND channel_id = ?");
        query.addBindValue(emoteProviderToString(provider));
        query.addBindValue(channelId);
    }
    query.exec();

    while (query.next()) {
        Emote emote(
            query.value(0).toString(),
            query.value(1).toString(),
            provider,
            QUrl(query.value(3).toString()),
            QUrl(query.value(4).toString()),
            QUrl(query.value(5).toString()),
            query.value(6).toBool(),
            query.value(7).toBool()
        );
        emotes.append(emote);
    }

    return emotes;
}

QHash<QString, Emote> EmoteDao::getEmoteMap(EmoteProvider provider, const QString& channelId)
{
    QHash<QString, Emote> emoteMap;
    QList<Emote> emotes = channelId.isEmpty() ? getGlobalEmotes(provider) : getChannelEmotes(provider, channelId);

    for (const Emote& emote : emotes) {
        emoteMap.insert(emote.code(), emote);
    }

    return emoteMap;
}

bool EmoteDao::insertEmote(const Emote& emote, const QString& channelId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("INSERT OR REPLACE INTO emotes (emote_id, code, provider, channel_id, url_1x, url_2x, url_4x, "
                  "is_animated, is_zero_width, expires_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(emote.id());
    query.addBindValue(emote.code());
    query.addBindValue(emoteProviderToString(emote.provider()));
    query.addBindValue(channelId.isEmpty() ? QVariant() : channelId);
    query.addBindValue(emote.url1x().toString());
    query.addBindValue(emote.url2x().toString());
    query.addBindValue(emote.url4x().toString());
    query.addBindValue(emote.isAnimated() ? 1 : 0);
    query.addBindValue(emote.isZeroWidth() ? 1 : 0);
    // Cache for 24 hours
    query.addBindValue(QDateTime::currentDateTime().addDays(1).toSecsSinceEpoch());

    if (!query.exec()) {
        qWarning() << "Failed to insert emote:" << query.lastError().text();
        return false;
    }

    return true;
}

bool EmoteDao::insertEmotes(const QList<Emote>& emotes, const QString& channelId)
{
    QSqlDatabase db = Database::instance()->db();
    db.transaction();

    for (const Emote& emote : emotes) {
        if (!insertEmote(emote, channelId)) {
            db.rollback();
            return false;
        }
    }

    return db.commit();
}

bool EmoteDao::deleteEmotesForProvider(EmoteProvider provider, const QString& channelId)
{
    QSqlQuery query(Database::instance()->db());

    if (channelId.isEmpty()) {
        query.prepare("DELETE FROM emotes WHERE provider = ? AND (channel_id IS NULL OR channel_id = '')");
        query.addBindValue(emoteProviderToString(provider));
    } else {
        query.prepare("DELETE FROM emotes WHERE provider = ? AND channel_id = ?");
        query.addBindValue(emoteProviderToString(provider));
        query.addBindValue(channelId);
    }

    if (!query.exec()) {
        qWarning() << "Failed to delete emotes:" << query.lastError().text();
        return false;
    }

    return true;
}

bool EmoteDao::deleteExpiredEmotes()
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM emotes WHERE expires_at < ?");
    query.addBindValue(QDateTime::currentDateTime().toSecsSinceEpoch());

    if (!query.exec()) {
        qWarning() << "Failed to delete expired emotes:" << query.lastError().text();
        return false;
    }

    return true;
}

bool EmoteDao::isEmoteCacheValid(EmoteProvider provider, const QString& channelId)
{
    QSqlQuery query(Database::instance()->db());

    if (channelId.isEmpty()) {
        query.prepare("SELECT COUNT(*) FROM emotes WHERE provider = ? AND "
                      "(channel_id IS NULL OR channel_id = '') AND expires_at > ?");
        query.addBindValue(emoteProviderToString(provider));
    } else {
        query.prepare("SELECT COUNT(*) FROM emotes WHERE provider = ? AND channel_id = ? AND expires_at > ?");
        query.addBindValue(emoteProviderToString(provider));
        query.addBindValue(channelId);
    }
    query.addBindValue(QDateTime::currentDateTime().toSecsSinceEpoch());
    query.exec();

    if (query.next()) {
        return query.value(0).toInt() > 0;
    }

    return false;
}

void EmoteDao::setEmoteCacheExpiry(EmoteProvider provider, const QString& channelId, const QDateTime& expiry)
{
    QSqlQuery query(Database::instance()->db());

    if (channelId.isEmpty()) {
        query.prepare("UPDATE emotes SET expires_at = ? WHERE provider = ? AND "
                      "(channel_id IS NULL OR channel_id = '')");
        query.addBindValue(expiry.toSecsSinceEpoch());
        query.addBindValue(emoteProviderToString(provider));
    } else {
        query.prepare("UPDATE emotes SET expires_at = ? WHERE provider = ? AND channel_id = ?");
        query.addBindValue(expiry.toSecsSinceEpoch());
        query.addBindValue(emoteProviderToString(provider));
        query.addBindValue(channelId);
    }
    query.exec();
}
