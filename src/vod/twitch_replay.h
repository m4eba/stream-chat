#ifndef TWITCH_REPLAY_H
#define TWITCH_REPLAY_H

#include "providers/twitch/twitch_chat_provider.h"
#include "replay_source.h"

/**
 * The chat that Twitch keeps with a VOD.
 */
class TwitchReplay : public ChatReplaySource {
public:
    explicit TwitchReplay(const Vod& vod);
    void load(qint64 from, bool withEarlier, const Handler& handler) override;

private:
    const Vod m_vod;
    TwitchChatProvider m_parser;
    int m_step = 1;  // Seconds to go on while there are no messages
};

#endif // TWITCH_REPLAY_H
