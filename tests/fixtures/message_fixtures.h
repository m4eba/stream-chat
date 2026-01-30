#ifndef MESSAGE_FIXTURES_H
#define MESSAGE_FIXTURES_H

#include <QString>
#include <QList>
#include "core/models/chat_message.h"
#include "core/models/chat_user.h"
#include "core/models/emote.h"

/**
 * Fixture factory for creating test chat messages and users
 */
namespace Fixtures {

/**
 * Simple message with basic text content
 */
ChatMessage simpleChatMessage(const QString& content = "Test message", const QString& userId = "123", const QString& username = "testuser");

/**
 * Message with emotes
 */
ChatMessage messageWithEmotes(const QList<Emote>& emotes);

/**
 * Message with badges
 */
ChatMessage messageWithBadges(const QStringList& badges = {"moderator/1"});

/**
 * Message that is a reply
 */
ChatMessage replyMessage(const QString& parentId, const QString& content = "This is a reply");

/**
 * Message marked as deleted
 */
ChatMessage deletedMessage();

/**
 * Moderator user
 */
ChatUser moderatorUser(const QString& username = "moduser");

/**
 * Subscriber user
 */
ChatUser subscriberUser(const QString& username = "subuser");

/**
 * Broadcaster/channel owner
 */
ChatUser broadcasterUser(const QString& username = "broadcasteruser");

/**
 * Regular user
 */
ChatUser regularUser(const QString& username = "regularuser");

}

#endif // MESSAGE_FIXTURES_H
