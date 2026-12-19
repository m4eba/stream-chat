#include "channel_lookup.h"
#include "core/network_urls.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>

namespace {
constexpr int TIMEOUT_MS = 15000;

bool belongsTo(const QString& host, const QString& domain)
{
    return host == domain || host.endsWith("." + domain);
}
}

ChannelLookup::ChannelLookup(QUrl kickApi, QObject* parent)
    : QObject(parent)
    , m_kickApi(std::move(kickApi))
{
}

ChannelLookup::Channel ChannelLookup::parse(const QString& input, PlatformType platform)
{
    Channel channel;
    channel.platform = platform;
    QString name = input.trimmed();

    if (name.contains('/')) {
        const QUrl url(name.contains("://") ? name : "https://" + name);
        const QString host = url.host().toLower();
        if (belongsTo(host, "twitch.tv")) channel.platform = PlatformType::Twitch;
        else if (belongsTo(host, "kick.com")) channel.platform = PlatformType::Kick;
        else return channel;

        QStringList path = url.path().split('/', Qt::SkipEmptyParts);
        // twitch.tv/popout/<name>/chat, twitch.tv/moderator/<name>, kick.com/popout/<name>/chat
        if (path.size() > 1 && (path.first() == "popout" || path.first() == "moderator")) path.removeFirst();
        name = path.value(0);
    } else if (name.startsWith('@') || name.startsWith('#')) {
        name.remove(0, 1);
    }

    static const QRegularExpression valid("^[A-Za-z0-9_-]{1,64}$");
    if (valid.match(name).hasMatch()) channel.name = name.toLower();
    return channel;
}

void ChannelLookup::find(const QString& input, PlatformType platform)
{
    cancel();
    const Channel channel = parse(input, platform);
    if (channel.name.isEmpty()) {
        emit failed("Enter a channel name or its Twitch or Kick address.");
        return;
    }

    // The proxy only knows Kick's user ids, so ask Kick for the channel id
    const QString api = channel.platform == PlatformType::Kick
        ? m_kickApi.toString() : apiProxyBaseUrl() + "/twitch/users/";
    QNetworkRequest request(QUrl(api + channel.name));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(TIMEOUT_MS);
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::finished, this,
            [this, reply = m_reply.data(), channel]() { onReply(reply, channel); });
}

void ChannelLookup::cancel()
{
    if (!m_reply) return;
    m_reply->disconnect(this);
    m_reply->abort();
    m_reply->deleteLater();
    m_reply.clear();
}

void ChannelLookup::onReply(QNetworkReply* reply, Channel channel)
{
    reply->deleteLater();
    m_reply.clear();

    const QString platform = platformDisplayName(channel.platform);
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) {
        emit failed(QString("There is no channel \"%1\" on %2.").arg(channel.name, platform));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "[ChannelLookup]" << platform << channel.name << reply->errorString();
        emit failed(QString("Could not reach %1. Check your connection and try again.").arg(platform));
        return;
    }

    const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
    if (channel.platform == PlatformType::Kick) {
        const QJsonObject user = object["user"].toObject();
        const qint64 id = object["id"].toInteger();
        if (id > 0) channel.id = QString::number(id);
        channel.displayName = user["username"].toString();
        channel.profileImageUrl = QUrl(user["profile_pic"].toString());
    } else {
        channel.id = object["id"].toString();
        channel.displayName = object["display_name"].toString();
        channel.profileImageUrl = QUrl(object["profile_image_url"].toString());
    }
    if (channel.id.isEmpty()) {
        emit failed(QString("%1 sent an unexpected answer. Try again later.").arg(platform));
        return;
    }
    if (channel.displayName.isEmpty()) channel.displayName = channel.name;
    emit found(channel);
}
