#ifndef PLATFORM_TYPE_H
#define PLATFORM_TYPE_H

#include <QString>

enum class PlatformType {
    Twitch,
    Kick,
    YouTube
};

inline QString platformTypeToString(PlatformType type) {
    switch (type) {
        case PlatformType::Twitch: return "twitch";
        case PlatformType::Kick: return "kick";
        case PlatformType::YouTube: return "youtube";
    }
    return "unknown";
}

inline PlatformType platformTypeFromString(const QString& str) {
    if (str.toLower() == "twitch") return PlatformType::Twitch;
    if (str.toLower() == "kick") return PlatformType::Kick;
    if (str.toLower() == "youtube") return PlatformType::YouTube;
    return PlatformType::Twitch;
}

inline QString platformDisplayName(PlatformType type) {
    switch (type) {
        case PlatformType::Twitch: return "Twitch";
        case PlatformType::Kick: return "Kick";
        case PlatformType::YouTube: return "YouTube";
    }
    return "Unknown";
}

#endif // PLATFORM_TYPE_H
