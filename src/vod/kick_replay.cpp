#include "kick_replay.h"
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include "services/http_handler.h"

namespace {

constexpr int WINDOW = 5000;       // An answer covers these milliseconds,
constexpr int CERTAINLY_ALL = 15;  // unless there are more messages than fit

// Kick only tells the second, but newer ids begin with the exact time
QDateTime exactTime(const ChatMessage& message)
{
    const QString id = QString(message.id()).remove('-');
    if (id.size() != 32 || id[12] != '7') return message.timestamp();
    bool ok = false;
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(id.left(12).toLongLong(&ok, 16));
    return ok && qAbs(time.msecsTo(message.timestamp())) < 2000 ? time : message.timestamp();
}

}  // namespace

KickReplay::KickReplay(const Vod& vod)
    : m_vod(vod)
{
}

void KickReplay::load(qint64 from, bool withEarlier, const Handler& handler)
{
    if (!m_hasBadges) {
        m_hasBadges = true;
        // Every seek can create a new replay, but they need to be loaded only once
        static QHash<QString, QJsonArray> known;
        const auto badges = known.constFind(m_vod.channelName);
        if (badges == known.cend()) {
            const QString url = "https://kick.com/api/v2/channels/" + m_vod.channelName;
            HttpHandler::instance()->getImpersonated(url, this, [=](HttpHandler::Result result, const QByteArray& data) {
                const QJsonArray loaded = QJsonDocument::fromJson(data)["subscriber_badges"].toArray();
                if (result == HttpHandler::Result::Success) known.insert(m_vod.channelName, loaded);
                m_subscriberBadges = KickMessage::parseSubscriberBadges(loaded);
                load(from, withEarlier, handler);
            });
            return;
        }
        m_subscriberBadges = KickMessage::parseSubscriberBadges(*badges);
    }
    if (!withEarlier) return loadFrom(from, {}, handler);
    get(QString("cursor=%1").arg(from * 1000), [=](const ReplayPage& page) {
        if (page.error.isEmpty()) loadFrom(from, page.messages, handler);
        else handler(page);
    });
}

void KickReplay::loadFrom(qint64 from, const QList<ChatMessage>& earlier, const Handler& handler)
{
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(from, Qt::UTC);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    get("start_time=" + time.toString("yyyy-MM-ddTHH:mm:ss.zzzZ"), [=](ReplayPage page) {
        // What is written later can't be in this answer
        setNext(page, from, m_vod.isRunning ? now : m_vod.start.addMSecs(qint64(1000 * m_vod.duration)).toMSecsSinceEpoch());
        page.messages = earlier + page.messages;
        handler(page);
    });
}

qint64 KickReplay::nextTime(qint64 from, const QList<ChatMessage>& messages)
{
    if (messages.size() < CERTAINLY_ALL) return from + WINDOW;
    return qBound(from + 1000, messages.last().timestamp().toMSecsSinceEpoch() / 1000 * 1000, from + WINDOW);
}

void KickReplay::setNext(ReplayPage& page, qint64 from, qint64 end)
{
    page.next = nextTime(from, page.messages);
    page.isEnd = page.next > end;
    if (page.isEnd) page.next = qMax(from, end);
}

void KickReplay::get(const QString& query, const Handler& handler)
{
    const QString url = "https://kick.com/api/v2/channels/" + m_vod.channelId + "/messages?" + query;
    HttpHandler::instance()->getImpersonated(url, this, [this, handler](HttpHandler::Result result,
                                                                       const QByteArray& data) {
        ReplayPage page;
        const QJsonValue messages = QJsonDocument::fromJson(data)["data"]["messages"];
        if (result != HttpHandler::Result::Success || !messages.isArray()) page.error = "Can't get the chat from Kick";
        qsizetype readable = 0;
        for (const QJsonValue& value : messages.toArray()) {
            const auto parsed = KickMessage::parse(value.toObject(), m_vod.channelId, m_subscriberBadges);
            if (!parsed) continue;
            ChatMessage message = *parsed;
            const bool hasTime = QDateTime::fromString(value["created_at"].toString(), Qt::ISODate).isValid();
            if (hasTime && !message.rawContent().isEmpty()) ++readable;
            message.setTimestamp(exactTime(message));
            page.messages.append(message);
        }
        const QString readError = this->readError(PlatformType::Kick, messages.toArray().size(), readable);
        if (page.error.isEmpty()) page.error = readError;
        std::stable_sort(page.messages.begin(), page.messages.end(), [](const ChatMessage& a, const ChatMessage& b) {
            return a.timestamp() < b.timestamp();
        });
        handler(page);
    });
}
