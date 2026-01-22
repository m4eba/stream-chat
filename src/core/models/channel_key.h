#ifndef CHANNEL_KEY_H
#define CHANNEL_KEY_H

#include <QString>
#include <QHash>
#include "platform_type.h"

/**
 * Lightweight identifier for a channel (platform + channelId).
 * Used as a key for sidebar entries, independent of account.
 */
struct ChannelKey {
    PlatformType platform = PlatformType::Twitch;
    QString channelId;

    ChannelKey() = default;
    ChannelKey(PlatformType p, const QString& id)
        : platform(p), channelId(id) {}

    bool operator==(const ChannelKey& other) const {
        return platform == other.platform && channelId == other.channelId;
    }

    bool operator!=(const ChannelKey& other) const {
        return !(*this == other);
    }

    bool isValid() const {
        return !channelId.isEmpty();
    }
};

inline uint qHash(const ChannelKey& key, uint seed = 0) {
    return qHash(key.channelId, seed) ^ qHash(static_cast<int>(key.platform), seed);
}

#endif // CHANNEL_KEY_H
