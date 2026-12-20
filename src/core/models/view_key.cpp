#include "view_key.h"
#include <QJsonDocument>

namespace {
// Layouts saved by test builds from before views had a type
std::optional<ViewKey> fromTestBuild(const QJsonObject& json)
{
    const QString channelId = json["channelId"].toString();
    for (const QString type : {"search", "filter"}) {
        const QString prefix = "@" + type + "/";
        if (!channelId.startsWith(prefix)) continue;
        const auto query = QByteArray::fromBase64(channelId.mid(prefix.size()).toLatin1(), QByteArray::Base64UrlEncoding);
        return ViewKey{type, {}, QJsonDocument::fromJson(query).object()["input"].toString()};
    }
    if (json["platform"].toInt() == static_cast<int>(PlatformType::YouTube) + 1 && !channelId.isEmpty())
        return ViewKey{channelId, {}, {}};
    return std::nullopt;
}
}

QJsonObject ViewKey::toJson() const
{
    QJsonObject json{
        {"contentType", type},
        {"platform", static_cast<int>(channel.platform)},
        {"channelId", channel.channelId},
        {"accountId", channel.accountId},
    };
    if (!argument.isEmpty()) json["argument"] = argument;
    return json;
}

std::optional<ViewKey> ViewKey::fromJson(const QJsonObject& json)
{
    if (const auto old = fromTestBuild(json)) return old;

    const int platform = json["platform"].toInt(-1);
    if (platform < 0 || platform > static_cast<int>(PlatformType::YouTube)) return std::nullopt;

    ViewKey key;
    key.type = json["contentType"].toString(CHAT);
    key.channel = {static_cast<PlatformType>(platform), json["channelId"].toString(), json["accountId"].toInt()};
    key.argument = json["argument"].toString();

    const QString oldView = json["view"].toString();  // Test builds with VODs
    if (oldView == "vods") {
        key.type = "vod-list";
    } else if (oldView.startsWith("vod/")) {
        key.type = key.isVideo() ? "vod" : "vod-chat";
        key.argument = oldView.mid(4);
    }
    return key;
}
