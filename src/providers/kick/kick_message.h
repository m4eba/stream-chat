#ifndef KICK_MESSAGE_H
#define KICK_MESSAGE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <optional>
#include "core/models/chat_message.h"

// Parsing of Kick chat messages, shared by the live connection and the raw chat logs
namespace KickMessage {

using SubscriberBadges = QMap<int, QString>;  // Months -> image URL

std::optional<ChatMessage> parse(const QJsonObject& data, const QString& channelId,
                                 const SubscriberBadges& subscriberBadges);
QJsonObject frameData(const QJsonObject& frame);  // An object, or one written as a string
SubscriberBadges parseSubscriberBadges(const QJsonArray& badges);

} // namespace KickMessage

#endif // KICK_MESSAGE_H
