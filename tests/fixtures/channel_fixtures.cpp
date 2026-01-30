#include "channel_fixtures.h"

namespace Fixtures {

Channel twitchChannel(const QString& name, const QString& displayName) {
    return Channel(name, name, displayName, PlatformType::Twitch);
}

Channel kickChannel(const QString& name, const QString& displayName) {
    return Channel(name, name, displayName, PlatformType::Kick);
}

Channel channelWithStream(PlatformType platform, const QString& name, int viewerCount, const QString& title) {
    Channel ch(name, name, name, platform);
    ch.setViewerCount(viewerCount);
    ch.setStreamTitle(title);
    ch.setLive(true);
    return ch;
}

Channel offlineChannel(PlatformType platform, const QString& name) {
    Channel ch(name, name, name, platform);
    ch.setLive(false);
    ch.setViewerCount(0);
    return ch;
}

Channel channelWithColor(const QString& color) {
    return Channel("colorchannel", "colorchannel", "ColorChannel", PlatformType::Twitch);
}

}
