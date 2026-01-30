#include "message_fixtures.h"
#include <QDateTime>
#include <QUrl>
#include <QRandomGenerator>

namespace Fixtures {

static int s_messageCounter = 0;

ChatMessage simpleChatMessage(const QString& content, const QString& userId, const QString& username) {
    ChatUser user(userId, username, username, PlatformType::Twitch);
    ChatMessage msg("msg-" + QString::number(++s_messageCounter), "channel-123", user, content, PlatformType::Twitch);
    msg.setTimestamp(QDateTime::currentDateTime());
    return msg;
}

ChatMessage messageWithEmotes(const QList<Emote>& emotes) {
    ChatMessage msg = simpleChatMessage("Message with emotes");
    // Emotes would be added through the message parsing system
    // This is a placeholder for fixture purposes
    return msg;
}

ChatMessage messageWithBadges(const QStringList& badges) {
    ChatMessage msg = simpleChatMessage("Message with badges");
    // Badges would be set through the message system
    return msg;
}

ChatMessage replyMessage(const QString& parentId, const QString& content) {
    ChatMessage msg = simpleChatMessage(content);
    msg.setReplyTo(parentId, "parentuser");
    return msg;
}

ChatMessage deletedMessage() {
    ChatMessage msg = simpleChatMessage("This message was deleted");
    msg.setDeleted(true);
    return msg;
}

ChatUser moderatorUser(const QString& username) {
    ChatUser user("mod-" + username, username, username, PlatformType::Twitch);
    user.setModerator(true);
    return user;
}

ChatUser subscriberUser(const QString& username) {
    ChatUser user("sub-" + username, username, username, PlatformType::Twitch);
    user.setSubscriber(true);
    return user;
}

ChatUser broadcasterUser(const QString& username) {
    ChatUser user("broadcaster-" + username, username, username, PlatformType::Twitch);
    user.setBroadcaster(true);
    return user;
}

ChatUser regularUser(const QString& username) {
    ChatUser user("user-" + username, username, username, PlatformType::Twitch);
    return user;
}

}
