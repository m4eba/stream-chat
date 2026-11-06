#include "sync_manager.h"
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QDebug>

QByteArray SyncManager::generateKey(int length)
{
    QByteArray key;
    key.reserve(length);
    for (int i = 0; i < length; ++i) {
        key.append(static_cast<char>(QRandomGenerator::system()->bounded(256)));
    }
    return key;
}

QByteArray SyncManager::encrypt(const QByteArray& data, const QByteArray& key)
{
    // Legacy wire format: this obfuscates data but provides no confidentiality.
    if (key.isEmpty()) return {};
    QByteArray result;
    result.reserve(data.size());
    for (int i = 0; i < data.size(); ++i) {
        result.append(data[i] ^ key[i % key.size()]);
    }
    return result;
}

QByteArray SyncManager::decrypt(const QByteArray& data, const QByteArray& key)
{
    // XOR is symmetric
    return encrypt(data, key);
}

QJsonObject SyncManager::serializePayload(const SyncPayload& payload)
{
    QJsonObject json;
    json["version"] = payload.version;
    json["expires"] = payload.expiresAt.toSecsSinceEpoch();

    // Accounts
    QJsonArray accountsArray;
    for (const SyncPayload::Account& acc : payload.accounts) {
        QJsonObject accObj;
        accObj["platform"] = platformTypeToString(acc.platform);
        accObj["userId"] = acc.userId;
        accObj["username"] = acc.username;
        accObj["displayName"] = acc.displayName;
        accObj["accessToken"] = acc.accessToken;
        accObj["refreshToken"] = acc.refreshToken;
        accObj["expiresAt"] = acc.expiresAt.toSecsSinceEpoch();
        accountsArray.append(accObj);
    }
    json["accounts"] = accountsArray;

    // Channels
    QJsonArray channelsArray;
    for (const SyncPayload::Channel& ch : payload.channels) {
        QJsonObject chObj;
        chObj["platform"] = platformTypeToString(ch.platform);
        chObj["channelId"] = ch.channelId;
        chObj["name"] = ch.name;
        chObj["displayName"] = ch.displayName;
        chObj["favorite"] = ch.isFavorite;
        channelsArray.append(chObj);
    }
    json["channels"] = channelsArray;

    return json;
}

bool SyncManager::deserializePayload(const QJsonObject& json, SyncPayload& payload)
{
    if (json["version"].toInt() != 1 || !json["accounts"].isArray() ||
        !json["channels"].isArray() || !json["expires"].isDouble()) return false;
    const qint64 expires = json["expires"].toInteger();
    if (expires <= 0 || expires > QDateTime::currentSecsSinceEpoch() + 300) return false;
    if (json["accounts"].toArray().size() > 1000 || json["channels"].toArray().size() > 1000)
        return false;
    payload.accounts.clear();
    payload.channels.clear();
    const auto validPlatform = [](const QJsonObject& object) {
        const QString platform = object["platform"].toString();
        return platform == "twitch" || platform == "kick" || platform == "youtube";
    };

    payload.version = json["version"].toInt();
    payload.expiresAt = QDateTime::fromSecsSinceEpoch(json["expires"].toInteger());

    // Parse accounts
    QJsonArray accountsArray = json["accounts"].toArray();
    for (const QJsonValue& val : accountsArray) {
        QJsonObject accObj = val.toObject();
        if (!validPlatform(accObj) || accObj["userId"].toString().isEmpty() ||
            accObj["username"].toString().isEmpty() || accObj["accessToken"].toString().isEmpty())
            return false;
        SyncPayload::Account acc;
        acc.platform = platformTypeFromString(accObj["platform"].toString());
        acc.userId = accObj["userId"].toString();
        acc.username = accObj["username"].toString();
        acc.displayName = accObj["displayName"].toString();
        acc.accessToken = accObj["accessToken"].toString();
        acc.refreshToken = accObj["refreshToken"].toString();
        acc.expiresAt = QDateTime::fromSecsSinceEpoch(accObj["expiresAt"].toInteger());
        payload.accounts.append(acc);
    }

    // Parse channels
    QJsonArray channelsArray = json["channels"].toArray();
    for (const QJsonValue& val : channelsArray) {
        QJsonObject chObj = val.toObject();
        if (!validPlatform(chObj) || chObj["channelId"].toString().isEmpty() ||
            chObj["name"].toString().isEmpty()) return false;
        SyncPayload::Channel ch;
        ch.platform = platformTypeFromString(chObj["platform"].toString());
        ch.channelId = chObj["channelId"].toString();
        ch.name = chObj["name"].toString();
        ch.displayName = chObj["displayName"].toString();
        ch.isFavorite = chObj["favorite"].toBool();
        payload.channels.append(ch);
    }

    return true;
}

SyncPayload SyncManager::parseSyncPayload(const QByteArray& qrData)
{
    SyncPayload payload;
    if (qrData.size() > 512 * 1024) return payload;

    // Parse: base64(key) + "|" + base64(encryptedData)
    QString qrString = QString::fromUtf8(qrData);
    int separatorPos = qrString.indexOf('|');

    if (separatorPos <= 0) {
        qWarning() << "[SyncManager] Invalid QR data format";
        return payload;
    }

    QByteArray key = QByteArray::fromBase64(qrString.left(separatorPos).toUtf8(), QByteArray::AbortOnBase64DecodingErrors);
    QByteArray encryptedData = QByteArray::fromBase64(qrString.mid(separatorPos + 1).toUtf8(), QByteArray::AbortOnBase64DecodingErrors);

    if (key.size() != 32 || encryptedData.isEmpty() || encryptedData.size() > 256 * 1024) {
        qWarning() << "[SyncManager] Failed to decode base64 data";
        return payload;
    }

    // Decrypt
    QByteArray decrypted = decrypt(encryptedData, key);

    // Parse JSON
    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(decrypted, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "[SyncManager] JSON parse error:" << error.errorString();
        return payload;
    }

    if (!deserializePayload(doc.object(), payload)) {
        qWarning() << "[SyncManager] Failed to deserialize payload";
        return SyncPayload();
    }

    payload.encryptionKey = key;
    payload.encryptedData = encryptedData;

    return payload;
}
