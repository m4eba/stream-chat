#include "kick_subscriptions.h"
#include "kick_emote_provider.h"
#include "core/logging.h"
#include "core/network_urls.h"
#include "services/http_handler.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <algorithm>

namespace {
constexpr int MAX_AGE_SECONDS = 1800;
constexpr int LOCKED_MAX_AGE_SECONDS = 30;  // Of the open channel
constexpr int PAUSE_MS = 250;  // Between two channels, so that Kick doesn't take it for an attack
}

KickSubscriptions::KickSubscriptions(KickEmoteProvider* provider, QObject* parent)
    : QObject(parent)
    , m_provider(provider)
{
}

void KickSubscriptions::check(const QString& username, const QStringList& channels, const QString& openChannel)
{
    if (username.isEmpty()) return;
    QSet<QString> wanted;
    for (const QString& channel : channels) if (!channel.isEmpty()) wanted.insert(channel.toLower());

    auto& known = m_users[username.toLower()];
    const bool isRemoved = known.removeIf([&wanted](const auto& entry) { return !wanted.contains(entry.key()); }) > 0;
    const auto now = QDateTime::currentDateTimeUtc();
    for (const QString& channel : std::as_const(wanted)) {
        Status& status = known[channel];
        const bool isOpenAndLocked = channel == openChannel.toLower() && isLocked(username, channel);
        const int maxAge = isOpenAndLocked ? LOCKED_MAX_AGE_SECONDS : MAX_AGE_SECONDS;
        if (status.checkedAt.isValid() && status.checkedAt.secsTo(now) < maxAge) continue;
        const Request request{username.toLower(), channel};
        if (m_pending.contains(request.key())) continue;
        m_pending.insert(request.key());
        m_queue.enqueue(request);
    }
    if (isRemoved) QTimer::singleShot(0, this, [this, username] { emit changed(username.toLower()); });
    if (!m_isRunning && !m_queue.isEmpty()) {
        m_isRunning = true;
        QTimer::singleShot(0, this, &KickSubscriptions::checkNext);
    }
}

void KickSubscriptions::keepUsers(const QStringList& usernames)
{
    m_users.removeIf([&usernames](const auto& user) { return !usernames.contains(user.key(), Qt::CaseInsensitive); });
}

QList<EmoteSection> KickSubscriptions::sections(const QString& username) const
{
    QList<EmoteSection> sections;
    for (const Status& status : m_users.value(username.toLower()))
        if (status.isSubscribed && !status.emotes.emotes.isEmpty()) sections.append(status.emotes);
    std::sort(sections.begin(), sections.end(), [](const EmoteSection& a, const EmoteSection& b) {
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    return sections;
}

bool KickSubscriptions::isLocked(const QString& username, const QString& channel) const
{
    const Status status = m_users.value(username.toLower()).value(channel.toLower());
    return status.isKnown && !status.isSubscribed && !status.isOwner;
}

KickSubscriptions::Status* KickSubscriptions::status(const Request& request)
{
    const auto user = m_users.find(request.username);
    if (user == m_users.end()) return nullptr;
    const auto entry = user->find(request.channel);
    return entry == user->end() ? nullptr : &*entry;
}

void KickSubscriptions::checkNext()
{
    while (!m_queue.isEmpty() && !status(m_queue.head())) m_pending.remove(m_queue.dequeue().key());
    if (m_queue.isEmpty()) {
        m_isRunning = false;
        return;
    }

    const Request request = m_queue.dequeue();
    const QString url = kickWebBaseUrl() + "/api/v2/channels/" + request.channel + "/users/" + request.username;
    HttpHandler::instance()->getImpersonated(url, this,
        [this, request](HttpHandler::Result result, const QByteArray& response) {
        QTimer::singleShot(PAUSE_MS, this, &KickSubscriptions::checkNext);
        const auto user = QJsonDocument::fromJson(response).object();
        if (result != HttpHandler::Result::Success || !user["badges"].isArray()) {
            qCDebug(lcEmotes) << "Kick: Failed to check the subscription to" << request.channel;
            m_pending.remove(request.key());
            return;  // Keeps what is known, and is tried again with the next check
        }

        Status status;
        status.isKnown = true;
        status.isOwner = user["is_channel_owner"].toBool();
        status.checkedAt = QDateTime::currentDateTimeUtc();
        // Not whether it is active: that is only whether the user shows it
        for (const auto& badge : user["badges"].toArray())
            if (badge.toObject()["type"].toString() == "subscriber") status.isSubscribed = true;
        if (status.isSubscribed) fetchEmotes(request);
        else finish(request, status);
    });
}

void KickSubscriptions::fetchEmotes(const Request& request)
{
    HttpHandler::instance()->getImpersonated(kickWebBaseUrl() + "/emotes/" + request.channel, this,
        [this, request](HttpHandler::Result result, const QByteArray& response) {
        const auto document = QJsonDocument::fromJson(response);
        if (result != HttpHandler::Result::Success || !document.isArray()) {
            m_pending.remove(request.key());
            return;
        }

        Status status;
        status.isKnown = true;
        status.isSubscribed = true;
        status.checkedAt = QDateTime::currentDateTimeUtc();
        for (const auto& section : m_provider->parseSections(document)) {
            // The channel's other emotes can only be used in its own chat
            for (const Emote& emote : section.emotes)
                if (m_provider->isSubscriberOnly(emote)) status.emotes.emotes.append(emote);
            if (status.emotes.title.isEmpty() && !status.emotes.emotes.isEmpty()) status.emotes.title = section.title;
        }
        finish(request, status);
    });
}

void KickSubscriptions::finish(const Request& request, const Status& status)
{
    m_pending.remove(request.key());
    Status* known = this->status(request);
    if (!known) return;
    const bool isSame = known->isKnown && known->isSubscribed == status.isSubscribed
        && known->isOwner == status.isOwner && known->emotes.emotes == status.emotes.emotes;
    *known = status;
    if (!isSame) emit changed(request.username);
}
