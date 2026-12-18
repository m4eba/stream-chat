#include "sync_payload.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
constexpr int VERSION = 1;
constexpr int MAX_ENTRIES = 1000;
constexpr int MAX_DATA_SIZE = 64 * 1024;
constexpr int CLOCK_SKEW_SECS = 60;  // The clocks of desktop and phone differ a little
constexpr int CODE_DATA_SIZE = 480;
constexpr int MAX_CODES = 200;

bool isKnownPlatform(const QJsonObject& object)
{
    const QString platform = object["platform"].toString();
    return platform == "twitch" || platform == "kick" || platform == "youtube";
}

bool hasText(const QJsonObject& object, const QStringList& keys)
{
    return std::all_of(keys.begin(), keys.end(),
                       [&object](const QString& key) { return !object[key].toString().isEmpty(); });
}
}

QByteArray SyncPayload::toData() const
{
    QJsonArray accountList;
    for (const Account& account : accounts) {
        accountList.append(QJsonObject{
            {"platform", platformTypeToString(account.platform)}, {"userId", account.userId},
            {"username", account.username}, {"displayName", account.displayName},
            {"accessToken", account.accessToken}, {"refreshToken", account.refreshToken},
            {"expiresAt", account.expiresAt.toSecsSinceEpoch()}});
    }
    QJsonArray channelList;
    for (const Channel& channel : channels) {
        channelList.append(QJsonObject{
            {"platform", platformTypeToString(channel.platform)}, {"channelId", channel.channelId},
            {"name", channel.name}, {"displayName", channel.displayName},
            {"image", channel.profileImageUrl.toString()}, {"favorite", channel.isFavorite}});
    }
    const QJsonObject json{{"version", VERSION}, {"expires", expiresAt.toSecsSinceEpoch()},
                           {"accounts", accountList}, {"channels", channelList}};
    return qCompress(QJsonDocument(json).toJson(QJsonDocument::Compact), 9);
}

SyncPayload SyncPayload::fromData(const QByteArray& data)
{
    if (data.isEmpty() || data.size() > MAX_DATA_SIZE) return {};
    const QJsonObject json = QJsonDocument::fromJson(qUncompress(data)).object();
    if (json["version"].toInt() != VERSION || !json["accounts"].isArray() || !json["channels"].isArray()) return {};

    const qint64 expires = json["expires"].toInteger();
    if (expires <= 0 || expires > QDateTime::currentSecsSinceEpoch() + VALID_SECS + CLOCK_SKEW_SECS) return {};

    const QJsonArray accountList = json["accounts"].toArray();
    const QJsonArray channelList = json["channels"].toArray();
    if (accountList.size() > MAX_ENTRIES || channelList.size() > MAX_ENTRIES) return {};

    SyncPayload payload;
    for (const auto& entry : accountList) {
        const QJsonObject object = entry.toObject();
        if (!isKnownPlatform(object) || !hasText(object, {"userId", "username", "accessToken"})) return {};
        payload.accounts.append({platformTypeFromString(object["platform"].toString()),
                                 object["userId"].toString(), object["username"].toString(),
                                 object["displayName"].toString(), object["accessToken"].toString(),
                                 object["refreshToken"].toString(),
                                 QDateTime::fromSecsSinceEpoch(object["expiresAt"].toInteger())});
    }
    for (const auto& entry : channelList) {
        const QJsonObject object = entry.toObject();
        if (!isKnownPlatform(object) || !hasText(object, {"channelId", "name"})) return {};
        payload.channels.append({platformTypeFromString(object["platform"].toString()),
                                 object["channelId"].toString(), object["name"].toString(),
                                 object["displayName"].toString(), QUrl(object["image"].toString()),
                                 object["favorite"].toBool()});
    }
    payload.expiresAt = QDateTime::fromSecsSinceEpoch(expires);
    return payload;
}

QStringList splitIntoSyncCodes(const QByteArray& data)
{
    const QByteArray text = data.toBase64();
    const qsizetype total = (text.size() + CODE_DATA_SIZE - 1) / CODE_DATA_SIZE;
    if (total > MAX_CODES) return {};

    // Codes of different exports must not be mixed up
    const QString id = QString::number(QRandomGenerator::global()->bounded(0x1000, 0x10000), 16);
    QStringList codes;
    for (qsizetype i = 0; i < total; ++i) {
        codes.append(QString("SCSYNC:%1:%2:%3:%4").arg(id).arg(i + 1).arg(total)
                         .arg(QString::fromLatin1(text.mid(i * CODE_DATA_SIZE, CODE_DATA_SIZE))));
    }
    return codes;
}

bool SyncCodeReader::add(const QString& code)
{
    static const QRegularExpression format("^SCSYNC:([0-9a-f]{4}):([0-9]{1,3}):([0-9]{1,3}):([A-Za-z0-9+/=]+)$");
    const auto match = format.match(code);
    if (!match.hasMatch()) return false;
    const int number = match.captured(2).toInt();
    const int total = match.captured(3).toInt();
    if (number < 1 || number > total || total > MAX_CODES) return false;

    if (m_id != match.captured(1) || m_total != total) {
        m_id = match.captured(1);
        m_total = total;
        m_parts.clear();
    }
    m_parts[number] = match.captured(4).toLatin1();
    return true;
}

QByteArray SyncCodeReader::data() const
{
    if (!isComplete()) return {};
    QByteArray text;
    for (const QByteArray& part : m_parts) text += part;
    return QByteArray::fromBase64(text);
}
