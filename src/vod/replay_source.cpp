#include "replay_source.h"
#include "kick_replay.h"
#include "log_replay.h"
#include "twitch_replay.h"
#include "vod_api.h"

std::unique_ptr<ChatReplaySource> ChatReplaySource::platform(const Vod& vod)
{
    if (vod.platform == PlatformType::Kick) return std::make_unique<KickReplay>(vod);
    return std::make_unique<TwitchReplay>(vod);
}

QString ChatReplaySource::readError(PlatformType platform, qsizetype entries, qsizetype readable)
{
    m_hasRead = m_hasRead || readable > 0;
    m_unreadable += entries - readable;
    return m_hasRead || m_unreadable < MANY_UNREADABLE ? QString() : VodApi::unreadableAnswer(platform);
}

std::unique_ptr<ChatReplaySource> ChatReplaySource::localLogs(const Vod& vod, const QString& channelName)
{
    return std::make_unique<LogReplay>(vod, channelName);
}
