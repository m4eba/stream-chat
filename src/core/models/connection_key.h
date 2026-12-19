#ifndef CONNECTION_KEY_H
#define CONNECTION_KEY_H

#include "platform_type.h"
#include <QStringList>
#include <QHash>

// Unique key for a connection: platform + channelId + accountId
struct ConnectionKey {
    // Search and filter panes keep their query in channelId, see MessageQuery. No platform allows
    // "@" in an ID, and the rest is base64url, so it can't collide with a channel or contain a colon.
    static constexpr const char* SEARCH_PREFIX = "@search/";
    static constexpr const char* FILTER_PREFIX = "@filter/";

    PlatformType platform = PlatformType::Twitch;
    QString channelId;
    int accountId = 0;

    bool operator==(const ConnectionKey& other) const {
        return platform == other.platform &&
               channelId == other.channelId &&
               accountId == other.accountId;
    }

    bool operator!=(const ConnectionKey& other) const {
        return !(*this == other);
    }

    // True for a log search or a live filter instead of a channel: there is nothing to connect to
    bool isQuery() const { return isFilter() || channelId.startsWith(QLatin1String(SEARCH_PREFIX)); }
    bool isFilter() const { return channelId.startsWith(QLatin1String(FILTER_PREFIX)); }

    QString toString() const {
        return QString("%1:%2:%3")
            .arg(static_cast<int>(platform))
            .arg(channelId)
            .arg(accountId);
    }

    static ConnectionKey fromString(const QString& str) {
        ConnectionKey key;
        key.platform = PlatformType::Twitch;
        key.accountId = 0;
        QStringList parts = str.split(':');
        if (parts.size() != 3 || parts[1].isEmpty()) return key;
        bool validPlatform = false;
        bool validAccount = false;
        const int platform = parts[0].toInt(&validPlatform);
        const int account = parts[2].toInt(&validAccount);
        if (!validPlatform || !validAccount || platform < 0 ||
            platform > static_cast<int>(PlatformType::YouTube) || account < 0) return key;
        key.platform = static_cast<PlatformType>(platform);
        key.channelId = parts[1];
        key.accountId = account;
        return key;
    }
};

inline uint qHash(const ConnectionKey& key, uint seed = 0) {
    return qHash(static_cast<int>(key.platform), seed) ^
           qHash(key.channelId, seed) ^
           qHash(key.accountId, seed);
}

#endif
