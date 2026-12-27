#ifndef KICK_SUBSCRIPTIONS_H
#define KICK_SUBSCRIPTIONS_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QStringList>
#include "core/models/emote.h"

class KickEmoteProvider;

// Finds out without a login which of some channels Kick users are subscribed to, from what
// kick.com shows about a chatter. It only answers for one channel at a time
class KickSubscriptions : public QObject {
    Q_OBJECT

public:
    KickSubscriptions(KickEmoteProvider* provider, QObject* parent);

    // Asks for the channels not asked for lately and forgets those not in the list. The open
    // channel is asked for sooner while it is locked: the user may just have subscribed
    void check(const QString& username, const QStringList& channels, const QString& openChannel = {});
    // Forgets all other users
    void keepUsers(const QStringList& usernames);
    // The subscriber emotes of the channels, which can be used in any channel
    QList<EmoteSection> sections(const QString& username) const;
    // Whether the user is known to lack the subscriber emotes of the channel
    bool isLocked(const QString& username, const QString& channel) const;

signals:
    void changed(const QString& username);

private:
    struct Status {
        bool isKnown = false;
        bool isSubscribed = false;
        bool isOwner = false;
        QDateTime checkedAt;
        EmoteSection emotes;
    };
    struct Request {
        QString username;
        QString channel;
        QString key() const { return username + '/' + channel; }
    };
    void checkNext();
    void fetchEmotes(const Request& request);
    void finish(const Request& request, const Status& status);
    // Null if the channel is no longer wanted
    Status* status(const Request& request);

    KickEmoteProvider* m_provider;
    QHash<QString, QHash<QString, Status>> m_users;  // By username, then by channel
    QQueue<Request> m_queue;
    QSet<QString> m_pending;  // Keys of the requests that are queued or running
    bool m_isRunning = false;
};

#endif // KICK_SUBSCRIPTIONS_H
