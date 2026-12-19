#ifndef MESSAGE_FRAGMENTS_H
#define MESSAGE_FRAGMENTS_H

#include <vector>
#include "core/models/chat_message.h"

// Splits a message into text, emotes, mentions and links. Third-party emotes are looked up
// for channelId; pass withEmotes = false to leave their codes as text.
std::vector<MessageFragment> parseMessageFragments(const ChatMessage& message, const QString& channelId,
                                                   bool withEmotes = true);

#endif // MESSAGE_FRAGMENTS_H
