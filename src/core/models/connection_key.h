#ifndef CONNECTION_KEY_H
#define CONNECTION_KEY_H

#include "platform_type.h"
#include <QStringList>
#include <QHash>

// Unique key for a connection: platform + channelId + accountId. Other views of a
// channel, which aren't connected to its live chat, differ by their view
struct ConnectionKey {
    PlatformType platform = PlatformType::Twitch;
    QString channelId;
    int accountId = 0;
    QString view;  // Empty: live chat or video. "vods": the list of VODs. "vod/<id>": a VOD

    static constexpr const char* VOD_LIST = "vods";

    static ConnectionKey vodList(PlatformType platform, const QString& channelId) {
        return {platform, channelId, 0, VOD_LIST};
    }
    static ConnectionKey vod(PlatformType platform, const QString& channelId, const QString& vodId) {
        return {platform, channelId, 0, "vod/" + vodId};
    }
    bool isLive() const { return view.isEmpty(); }
    bool isVodList() const { return view == VOD_LIST; }
    bool isVod() const { return view.startsWith("vod/"); }
    QString vodId() const { return isVod() ? view.mid(4) : QString(); }
    QString title(const QString& channelName) const {
        return isVodList() ? channelName + " VODs" : isVod() ? channelName + " VOD" : channelName;
    }

    bool operator==(const ConnectionKey& other) const {
        return platform == other.platform &&
               channelId == other.channelId &&
               accountId == other.accountId &&
               view == other.view;
    }

    bool operator!=(const ConnectionKey& other) const {
        return !(*this == other);
    }

    QString toString() const {
        return QString("%1:%2:%3")
            .arg(static_cast<int>(platform))
            .arg(channelId)
            .arg(accountId) + (view.isEmpty() ? QString() : ":" + view);
    }

    static ConnectionKey fromString(const QString& str) {
        ConnectionKey key;
        key.platform = PlatformType::Twitch;
        key.accountId = 0;
        QStringList parts = str.split(':');
        if (parts.size() < 3 || parts.size() > 4 || parts[1].isEmpty()) return key;
        bool validPlatform = false;
        bool validAccount = false;
        const int platform = parts[0].toInt(&validPlatform);
        const int account = parts[2].toInt(&validAccount);
        if (!validPlatform || !validAccount || platform < 0 ||
            platform > static_cast<int>(PlatformType::YouTube) || account < 0) return key;
        ConnectionKey view;
        view.view = parts.value(3);
        if (parts.size() == 4 && !view.isVodList() && view.vodId().isEmpty()) return key;
        key.platform = static_cast<PlatformType>(platform);
        key.channelId = parts[1];
        key.accountId = account;
        key.view = view.view;
        return key;
    }
};

inline uint qHash(const ConnectionKey& key, uint seed = 0) {
    return qHash(static_cast<int>(key.platform), seed) ^
           qHash(key.channelId, seed) ^
           qHash(key.accountId, seed) ^
           qHash(key.view, seed);
}

#endif
