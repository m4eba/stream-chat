#ifndef EMOTE_DAO_H
#define EMOTE_DAO_H

#include <QObject>
#include <QList>
#include <QHash>
#include "core/models/emote.h"

class EmoteDao : public QObject {
    Q_OBJECT

public:
    explicit EmoteDao(QObject* parent = nullptr);

    QList<Emote> getGlobalEmotes(EmoteProvider provider);
    QList<Emote> getChannelEmotes(EmoteProvider provider, const QString& channelId);
    QHash<QString, Emote> getEmoteMap(EmoteProvider provider, const QString& channelId = QString());

    bool insertEmote(const Emote& emote, const QString& channelId = QString());
    bool insertEmotes(const QList<Emote>& emotes, const QString& channelId = QString());

    bool deleteEmotesForProvider(EmoteProvider provider, const QString& channelId = QString());
    bool deleteExpiredEmotes();

    bool isEmoteCacheValid(EmoteProvider provider, const QString& channelId = QString());
    void setEmoteCacheExpiry(EmoteProvider provider, const QString& channelId, const QDateTime& expiry);
};

#endif // EMOTE_DAO_H
