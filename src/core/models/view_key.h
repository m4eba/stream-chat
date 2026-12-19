#ifndef VIEW_KEY_H
#define VIEW_KEY_H

#include "connection_key.h"
#include <QJsonObject>
#include <optional>

// What a pane shows. Only chats are also connections: ChatConnectionManager takes a
// ConnectionKey, and there is no conversion, so another view can't connect by accident.
struct ViewKey {
    static constexpr const char* CHAT = "chat";
    static constexpr const char* VIDEO = "video";

    QString type = CHAT;    // ID of a ViewType
    ConnectionKey channel;  // Without a channelId if the view doesn't belong to a channel
    QString argument;       // Whatever else tells two views of this type apart, e.g. the ID of a VOD

    static ViewKey chat(const ConnectionKey& channel) { return {CHAT, channel, {}}; }
    static ViewKey video(const ConnectionKey& channel) { return {VIDEO, channel, {}}; }

    bool isChat() const { return type == CHAT; }
    bool isVideo() const { return type == VIDEO; }
    bool hasChannel() const { return !channel.channelId.isEmpty(); }

    bool operator==(const ViewKey& other) const {
        return type == other.type && channel == other.channel && argument == other.argument;
    }
    bool operator!=(const ViewKey& other) const { return !(*this == other); }

    // Saved layouts. Nothing if the data is invalid
    QJsonObject toJson() const;
    static std::optional<ViewKey> fromJson(const QJsonObject& json);
};

inline uint qHash(const ViewKey& key, uint seed = 0) {
    return qHash(key.type, seed) ^ qHash(key.channel, seed) ^ qHash(key.argument, seed);
}

#endif
