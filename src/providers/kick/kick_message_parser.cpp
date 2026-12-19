#include "kick_chat_provider.h"
#include "kick_badge_svgs.h"
#include "core/logging.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

ChatMessage KickChatProvider::parseMessage(const QJsonObject& data)
{
    QString messageId = data["id"].toString();
    QString rawContent = data["content"].toString();
    if (messageId.isEmpty() || !data["sender"].isObject()) return {};

    // Parse inline emotes: [emote:ID:NAME] format
    // Replace with just the emote name and track positions
    QList<NativeEmotePosition> nativeEmotes;
    QString content;
    static QRegularExpression emoteRegex(R"(\[emote:(\d+):([^\]]+)\])");

    int lastPos = 0;
    QRegularExpressionMatchIterator it = emoteRegex.globalMatch(rawContent);
    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        // Add text before emote
        content += rawContent.mid(lastPos, match.capturedStart() - lastPos);

        QString emoteId = match.captured(1);
        QString emoteName = match.captured(2);

        // Track emote position in the cleaned content
        NativeEmotePosition ep;
        ep.emoteId = emoteId;
        ep.startPos = content.length();
        ep.endPos = content.length() + emoteName.length() - 1;
        nativeEmotes.append(ep);

        // Add emote name to content
        content += emoteName;
        lastPos = match.capturedEnd();
    }
    // Add remaining text
    content += rawContent.mid(lastPos);

    QJsonObject sender = data["sender"].toObject();
    QString userId = QString::number(sender["id"].toInteger());
    QString username = sender["username"].toString();
    QString slug = sender["slug"].toString(username.toLower());

    ChatUser user(userId, slug, username, PlatformType::Kick);

    // Parse identity (badges and color)
    QJsonObject identity = sender["identity"].toObject();
    QString colorStr = identity["color"].toString();
    if (!colorStr.isEmpty()) {
        user.setColor(QColor(colorStr));
    }

    // Parse badges with image URLs
    QList<UserBadge> badges;
    QJsonArray badgeArray = identity["badges"].toArray();
    for (const QJsonValue& val : badgeArray) {
        QJsonObject badgeObj = val.toObject();
        UserBadge badge;
        badge.id = badgeObj["type"].toString();
        badge.name = badgeObj["text"].toString();

        // Debug badge data - print full badge object
        qCDebug(lcKick) << "[Kick] Badge type:" << badge.id << "text:" << badge.name
                 << "count:" << badgeObj["count"].toInt()
                 << "full:" << QJsonDocument(badgeObj).toJson(QJsonDocument::Compact);

        // Set badge image URL based on badge type and count
        int count = badgeObj["count"].toInt();
        badge.imageUrl = getBadgeImageUrl(badge.id, count);
        qCDebug(lcKick) << "[Kick] Badge URL:" << badge.imageUrl.toString();

        badges.append(badge);

        // Set status flags
        if (badge.id == "moderator") {
            user.setModerator(true);
        } else if (badge.id == "subscriber") {
            user.setSubscriber(true);
        } else if (badge.id == "vip") {
            user.setVip(true);
        } else if (badge.id == "broadcaster") {
            user.setBroadcaster(true);
        }
    }
    user.setBadges(badges);

    ChatMessage msg(messageId, m_channelId, user, content, PlatformType::Kick);

    // Parse timestamp
    QString createdAt = data["created_at"].toString();
    if (!createdAt.isEmpty()) {
        msg.setTimestamp(QDateTime::fromString(createdAt, Qt::ISODate));
    }

    // Set emotes parsed from inline [emote:ID:NAME] format
    msg.setNativeEmotes(nativeEmotes);
    // Written as a string in the chat of VODs
    const QJsonValue metadataValue = data["metadata"];
    const auto metadata = metadataValue.isString()
        ? QJsonDocument::fromJson(metadataValue.toString().toUtf8()).object() : metadataValue.toObject();
    const QString replyId = data["thread_parent_id"].toString(
        metadata["original_message"].toObject()["id"].toString());
    if (!replyId.isEmpty()) {
        msg.setReplyTo(replyId, metadata["original_sender"].toObject()["username"].toString());
    }

    return msg;
}

QList<ChatMessage> KickChatProvider::parseRawLog(const QStringList& lines)
{
    QList<ChatMessage> messages;
    for (const QString& line : lines) {
        const QJsonObject frame = QJsonDocument::fromJson(line.toUtf8()).object();
        const QString event = frame["event"].toString();
        if (event == "App\\Events\\ChatMessageEvent") {
            const ChatMessage message = parseMessage(frameData(frame));
            if (message.isValid()) messages.append(message);
        } else if (event == "App\\Events\\MessageDeletedEvent") {
            markDeleted(messages, frameData(frame)["message"].toObject()["id"].toString());
        }
    }
    return messages;
}

QJsonObject KickChatProvider::frameData(const QJsonObject& frame)
{
    const QJsonValue data = frame["data"];  // An object, or one written as a string
    return data.isObject() ? data.toObject()
        : QJsonDocument::fromJson(data.toString().toUtf8()).object();
}

void KickChatProvider::loadSubscriberBadges(const QJsonArray& badges)
{
    m_subscriberBadges.clear();
    for (const auto& value : badges) {
        const auto badge = value.toObject();
        const auto url = badge["badge_image"].toObject()["src"].toString();
        if (!url.isEmpty()) m_subscriberBadges[badge["months"].toInt()] = url;
    }
}

QUrl KickChatProvider::getBadgeImageUrl(const QString& badgeType, int count)
{
    QString type = badgeType.toLower();

    // For subscriber badges, use channel-specific badge images based on months
    if (type == "subscriber" && !m_subscriberBadges.isEmpty()) {
        // Find the highest tier that matches the subscriber months
        // Tiers are typically: 1, 2, 3, 6, 9, 12 months
        QString badgeUrl;
        for (auto it = m_subscriberBadges.constBegin(); it != m_subscriberBadges.constEnd(); ++it) {
            if (count >= it.key()) {
                badgeUrl = it.value();
            }
        }
        if (!badgeUrl.isEmpty()) {
            return QUrl(badgeUrl);
        }
    }

    // Official Kick badges are inline SVGs - we embed them as data URIs
    // Badge SVGs are defined in kick_badge_svgs.h
    QString svg;
    if (type == "vip") {
        svg = KickBadges::VIP_SVG;
    } else if (type == "founder") {
        svg = KickBadges::FOUNDER_SVG;
    } else if (type == "og") {
        svg = KickBadges::OG_SVG;
    } else if (type == "moderator") {
        svg = KickBadges::MODERATOR_SVG;
    } else if (type == "broadcaster") {
        svg = KickBadges::BROADCASTER_SVG;
    } else if (type == "verified") {
        svg = KickBadges::VERIFIED_SVG;
    } else if (type == "staff") {
        svg = KickBadges::STAFF_SVG;
    } else if (type == "sub_gifter" || type == "subgifter") {
        // Select tiered gift badge based on count
        if (count >= 500) {
            svg = KickBadges::SUB_GIFTER_500_SVG;
        } else if (count >= 450) {
            svg = KickBadges::SUB_GIFTER_450_SVG;
        } else if (count >= 400) {
            svg = KickBadges::SUB_GIFTER_400_SVG;
        } else if (count >= 350) {
            svg = KickBadges::SUB_GIFTER_350_SVG;
        } else if (count >= 300) {
            svg = KickBadges::SUB_GIFTER_300_SVG;
        } else if (count >= 250) {
            svg = KickBadges::SUB_GIFTER_250_SVG;
        } else if (count >= 200) {
            svg = KickBadges::SUB_GIFTER_200_SVG;
        } else if (count >= 150) {
            svg = KickBadges::SUB_GIFTER_150_SVG;
        } else if (count >= 100) {
            svg = KickBadges::SUB_GIFTER_100_SVG;
        } else if (count >= 50) {
            svg = KickBadges::SUB_GIFTER_50_SVG;
        } else if (count >= 25) {
            svg = KickBadges::SUB_GIFTER_25_SVG;
        } else if (count >= 10) {
            svg = KickBadges::SUB_GIFTER_10_SVG;
        } else if (count >= 5) {
            svg = KickBadges::SUB_GIFTER_5_SVG;
        } else {
            svg = KickBadges::SUB_GIFTER_1_SVG;
        }
    } else if (type == "subscriber") {
        // Default subscriber badge when channel has no custom badges
        svg = KickBadges::SUBSCRIBER_SVG;
    } else if (type == "sidekick") {
        svg = KickBadges::SIDEKICK_SVG;
    } else if (type == "trainwreckstv") {
        svg = KickBadges::TRAINWRECKSTV_SVG;
    }

    if (!svg.isEmpty()) {
        // Return as data URI
        QByteArray svgData = svg.toUtf8();
        return QUrl("data:image/svg+xml;base64," + svgData.toBase64());
    }

    return QUrl();
}
