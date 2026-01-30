#ifndef CHANNEL_FIXTURES_H
#define CHANNEL_FIXTURES_H

#include "core/models/channel.h"
#include "core/models/platform_type.h"
#include <QString>

/**
 * Fixture factory for creating test channels
 */
namespace Fixtures {

/**
 * Basic Twitch channel
 */
Channel twitchChannel(const QString& name = "testchannel", const QString& displayName = "TestChannel");

/**
 * Basic Kick channel
 */
Channel kickChannel(const QString& name = "testchannel", const QString& displayName = "TestChannel");

/**
 * Channel with stream information
 */
Channel channelWithStream(PlatformType platform = PlatformType::Twitch,
                          const QString& name = "streamingchannel",
                          int viewerCount = 100,
                          const QString& title = "Test Stream");

/**
 * Offline channel
 */
Channel offlineChannel(PlatformType platform = PlatformType::Twitch,
                       const QString& name = "offlinechannel");

/**
 * Channel with custom color
 */
Channel channelWithColor(const QString& color = "#FF0000");

}

#endif // CHANNEL_FIXTURES_H
