#ifndef KICK_REPLAY_H
#define KICK_REPLAY_H

#include "providers/kick/kick_message.h"
#include "replay_source.h"

/**
 * The chat that Kick keeps. It isn't bound to a VOD, only to the time.
 */
class KickReplay : public ChatReplaySource {
public:
    explicit KickReplay(const Vod& vod);
    void load(qint64 from, bool withEarlier, const Handler& handler) override;

    // Where to continue after the messages from that time on
    static qint64 nextTime(qint64 from, const QList<ChatMessage>& messages);
    // Also tells if nothing comes after it. end: until when there can be messages
    static void setNext(ReplayPage& page, qint64 from, qint64 end);

private:
    void get(const QString& query, const Handler& handler);
    void loadFrom(qint64 from, const QList<ChatMessage>& earlier, const Handler& handler);

    const Vod m_vod;
    KickMessage::SubscriberBadges m_subscriberBadges;
    bool m_hasBadges = false;
};

#endif // KICK_REPLAY_H
