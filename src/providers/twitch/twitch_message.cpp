#include "twitch_message.h"
#include "core/color_utils.h"
#include "services/badge_cache.h"
#include <QJsonArray>
#include <QUuid>

namespace {
QList<UserBadge> parseBadges(const QString& badgeString, const QString& channelName)
{
    QList<UserBadge> badges;
    if (badgeString.isEmpty()) return badges;

    BadgeCache* badgeCache = BadgeCache::instance();

    QStringList badgeParts = badgeString.split(',');
    for (const QString& part : badgeParts) {
        // Badge format: name/version
        UserBadge badge;
        badge.id = part;

        // Extract name from badge id (e.g., "subscriber/12" -> "subscriber")
        int slashIndex = part.indexOf('/');
        badge.name = slashIndex > 0 ? part.left(slashIndex) : part;

        // Get URL from badge cache (checks channel first, then global)
        QUrl badgeUrl = badgeCache->getBadgeUrl(part, channelName);
        badge.imageUrl = badgeUrl;

        badges.append(badge);
    }

    return badges;
}
}

namespace TwitchMessage {

std::optional<IrcLine> parseLine(const QString& rawLine)
{
    IrcLine line;
    auto& tags = line.tags;
    QString message = rawLine;

    if (message.startsWith('@')) {
        int spaceIndex = message.indexOf(' ');
        if (spaceIndex < 0) return std::nullopt;
        QString tagString = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);

        QStringList tagPairs = tagString.split(';');
        for (const QString& pair : tagPairs) {
            int eqIndex = pair.indexOf('=');
            if (eqIndex > 0) {
                QString key = pair.left(eqIndex);
                QString value = pair.mid(eqIndex + 1);
                QString decoded;
                for (qsizetype i = 0; i < value.size(); ++i) {
                    if (value[i] != '\\') {
                        decoded.append(value[i]);
                        continue;
                    }
                    if (++i == value.size()) break;
                    switch (value[i].unicode()) {
                    case 's': decoded.append(' '); break;
                    case 'n': decoded.append('\n'); break;
                    case 'r': decoded.append('\r'); break;
                    case ':': decoded.append(';'); break;
                    default: decoded.append(value[i]); break;
                    }
                }
                value = decoded;
                tags.insert(key, value);
            }
        }
    }

    // Parse IRC prefix and command
    if (message.startsWith(':')) {
        int spaceIndex = message.indexOf(' ');
        if (spaceIndex < 0) return std::nullopt;
        line.prefix = message.mid(1, spaceIndex - 1);
        message = message.mid(spaceIndex + 1);
    }

    line.command = message.section(' ', 0, 0);
    line.message = message;
    return line;
}

QString IrcLine::text() const
{
    const int colonIndex = message.indexOf(':', 1);
    return colonIndex > 0 ? message.mid(colonIndex + 1) : QString();
}

ChatMessage parseChatMessage(const IrcLine& line, const QString& channelId, const QString& channelName)
{
    const QString raw = line.text();
    auto tags = line.tags;
    // PRIVMSG has no login tag, and a localized display name doesn't contain the login
    const int loginEnd = line.prefix.indexOf('!');
    if (!tags.contains("login") && loginEnd > 0) tags.insert("login", line.prefix.left(loginEnd));

    QString messageId = tags.value("id", QUuid::createUuid().toString());
    ChatUser user = parseUser(tags, channelName);

    ChatMessage msg(messageId, channelId, user, raw, PlatformType::Twitch);

    // Set timestamp
    QString tmiSent = tags.value("tmi-sent-ts");
    if (!tmiSent.isEmpty()) {
        msg.setTimestamp(QDateTime::fromMSecsSinceEpoch(tmiSent.toLongLong()));
    }

    // Check for action message (/me) — strip \x01ACTION ...\x01 wrapper
    bool isAction = raw.startsWith("\x01" "ACTION ") && raw.endsWith("\x01");
    if (isAction) {
        msg.setMessageType(MessageType::Action);
        QString stripped = raw.mid(8, raw.length() - 9);  // remove "\x01" "ACTION " prefix and "\x01" suffix
        msg.setRawContent(stripped);
    }

    // Check for first message
    if (tags.value("first-msg") == "1") {
        msg.setFirstMessage(true);
    }

    // Check for highlighted message
    if (tags.value("msg-id") == "highlighted-message") {
        msg.setHighlighted(true);
    }

    // Handle reply
    QString replyTo = tags.value("reply-parent-msg-id");
    QString replyUser = tags.value("reply-parent-user-login");
    if (!replyTo.isEmpty()) {
        msg.setReplyTo(replyTo, replyUser);
    }

    // Parse Twitch native emotes from the emotes tag
    QString emotesTag = tags.value("emotes");
    if (!emotesTag.isEmpty()) {
        QList<NativeEmotePosition> nativeEmotes;
        // Emote positions reference the original raw text. For ACTION messages,
        // we stripped the 8-char "\x01" "ACTION " prefix, so shift positions back.
        int offset = isAction ? 8 : 0;
        // Format: emote_id:start-end,start-end/emote_id:start-end
        QStringList emoteParts = emotesTag.split('/');
        for (const QString& part : emoteParts) {
            int colonIdx = part.indexOf(':');
            if (colonIdx > 0) {
                QString emoteId = part.left(colonIdx);
                QString positions = part.mid(colonIdx + 1);
                QStringList posList = positions.split(',');
                for (const QString& pos : posList) {
                    QStringList range = pos.split('-');
                    if (range.size() == 2) {
                        NativeEmotePosition ep;
                        ep.emoteId = emoteId;
                        ep.startPos = range[0].toInt() - offset;
                        ep.endPos = range[1].toInt() - offset;
                        nativeEmotes.append(ep);
                    }
                }
            }
        }
        msg.setNativeEmotes(nativeEmotes);
    }

    return msg;
}

ChatMessage parseVodComment(const QJsonObject& comment, const QString& channelId, const QString& channelName)
{
    const QJsonObject user = comment["commenter"].toObject();  // Deleted accounts have none
    const QJsonObject content = comment["message"].toObject();
    const QString login = user["login"].toString("deleted");
    const QDateTime sent = QDateTime::fromString(comment["createdAt"].toString(), Qt::ISODateWithMs);

    QStringList badges;
    for (const QJsonValue& badge : content["userBadges"].toArray())
        if (const QString set = badge["setID"].toString(); !set.isEmpty())
            badges.append(set + '/' + badge["version"].toString());

    QString text;
    QList<NativeEmotePosition> emotes;
    for (const QJsonValue& fragment : content["fragments"].toArray()) {
        const QString part = fragment["text"].toString();
        const QString emote = fragment["emote"]["emoteID"].toString();
        if (!emote.isEmpty() && !part.isEmpty())
            emotes.append({emote, int(text.size()), int(text.size() + part.size() - 1)});
        text += part;
    }

    IrcLine line;
    line.message = " :" + text;
    line.tags = {{"id", comment["id"].toString()},
                 {"user-id", user["id"].toString()},
                 {"login", login},
                 {"display-name", user["displayName"].toString(login)},
                 {"color", content["userColor"].toString()},
                 {"badges", badges.join(',')},
                 {"tmi-sent-ts", QString::number(sent.toMSecsSinceEpoch())}};
    ChatMessage message = parseChatMessage(line, channelId, channelName);
    message.setNativeEmotes(emotes);
    return message;
}

ChatUser parseUser(const QHash<QString, QString>& tags, const QString& channelName)
{
    QString userId = tags.value("user-id");
    QString login = tags.value("login", tags.value("display-name").toLower());
    QString displayName = tags.value("display-name", login);

    ChatUser user(userId, login, displayName, PlatformType::Twitch);

    // Users who never chose a color send an empty tag. Key the default on the display
    // name: USERSTATE has no user-id or login tag, so those would not match PRIVMSG.
    QString color = tags.value("color");
    user.setColor(color.isEmpty() ? ColorUtils::defaultTwitchColor(displayName) : QColor(color));

    // Parse badges
    user.setBadges(parseBadges(tags.value("badges"), channelName));

    // Set status flags based on badges
    for (const UserBadge& badge : user.badges()) {
        if (badge.id.startsWith("moderator/")) {
            user.setModerator(true);
        } else if (badge.id.startsWith("subscriber/")) {
            user.setSubscriber(true);
        } else if (badge.id.startsWith("vip/")) {
            user.setVip(true);
        } else if (badge.id.startsWith("broadcaster/")) {
            user.setBroadcaster(true);
        }
    }

    return user;
}

} // namespace TwitchMessage
