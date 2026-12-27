#ifndef MESSAGE_FRAGMENTS_H
#define MESSAGE_FRAGMENTS_H

#include <vector>
#include "core/models/chat_message.h"
#include "core/models/connection_key.h"

// Splits a message into text, emotes, mentions and links. Third-party emotes are looked up
// for channelId; pass withEmotes = false to leave their codes as text. A
// sender account adds the emotes it is subscribed to.
std::vector<MessageFragment> parseMessageFragments(const ChatMessage& message, const QString& channelId,
                                                   bool withEmotes = true, int senderAccountId = 0);
// For a message of an open chat, with the sender's own emotes if it was sent from here
std::vector<MessageFragment> parseLiveFragments(const ChatMessage& message, const ConnectionKey& chat);

// The message as it is sent. Kick only shows emotes that are written as [emote:ID:NAME]
QString withEmoteTags(const QString& message, PlatformType platform, const QString& emoteChannelId,
                      int accountId = 0);

#endif // MESSAGE_FRAGMENTS_H
