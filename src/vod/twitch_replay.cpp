#include "twitch_replay.h"
#include <QJsonArray>
#include <QJsonObject>
#include "providers/twitch/twitch_message.h"
#include "services/badge_cache.h"
#include "twitch_vods.h"

TwitchReplay::TwitchReplay(const Vod& vod)
    : m_vod(vod)
{
    BadgeCache::instance()->loadGlobalBadges();
    BadgeCache::instance()->loadChannelBadges(vod.channelName);
}

void TwitchReplay::load(qint64 from, bool, const Handler& handler)
{
    static const QString QUERY =
        "query($id:ID,$offset:Int){video(id:$id){comments(contentOffsetSeconds:$offset){pageInfo{hasNextPage} "
        "edges{node{id createdAt commenter{id login displayName} message{userColor userBadges{setID version} "
        "fragments{text emote{emoteID}}}}}}}}";
    const qint64 start = m_vod.start.toMSecsSinceEpoch();
    const int offset = int(qMax<qint64>(0, (from - start) / 1000));

    // A page always begins some seconds before the offset
    TwitchVods::query(TwitchVods::request(QUERY, {{"id", m_vod.id}, {"offset", offset}}), this,
                      [this, start, offset, handler](const QJsonValue& answer, const QString& error) {
        ReplayPage page;
        const QJsonValue comments = answer["data"]["video"]["comments"];
        if (!comments.isObject()) {
            page.error = error.isEmpty() ? "Twitch has no chat for this VOD" : error;
            return handler(page);
        }
        const QJsonArray edges = comments["edges"].toArray();
        qsizetype readable = 0;
        for (const QJsonValue& edge : edges) {
            const ChatMessage message = TwitchMessage::parseVodComment(edge["node"].toObject(), m_vod.channelId,
                                                                              m_vod.channelName.toLower());
            if (!message.isValid()) continue;
            page.messages.append(message);
            const bool hasTime = QDateTime::fromString(edge["node"]["createdAt"].toString(), Qt::ISODate).isValid();
            if (hasTime && !message.rawContent().isEmpty()) ++readable;
        }
        page.error = readError(PlatformType::Twitch, edges.size(), readable);
        const int last = page.messages.isEmpty()
            ? 0 : int((page.messages.last().timestamp().toMSecsSinceEpoch() - start) / 1000);
        m_step = last > offset ? 1 : qMin(2 * m_step, 32);
        page.next = start + 1000LL * (last > offset ? last : offset + m_step / 2);
        page.isEnd = !comments["pageInfo"]["hasNextPage"].toBool();
        handler(page);
    });
}
