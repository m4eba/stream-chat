#include "sync_manager.h"
#include "account_manager.h"
#include "channel_store.h"
#include "database/account_dao.h"
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QCryptographicHash>
#include <QDebug>

#ifdef HAVE_QRENCODE
#include <qrencode.h>
#endif

SyncManager* SyncManager::s_instance = nullptr;

SyncManager* SyncManager::instance()
{
    if (!s_instance) {
        s_instance = new SyncManager();
    }
    return s_instance;
}

SyncManager::SyncManager(QObject* parent)
    : QObject(parent)
{
}

int SyncManager::accountCount() const
{
    return AccountManager::instance()->getAllAccounts().size();
}

int SyncManager::channelCount() const
{
    return ChannelStore::instance()->channelCount();
}

QByteArray SyncManager::generateKey(int length)
{
    QByteArray key;
    key.reserve(length);
    for (int i = 0; i < length; ++i) {
        key.append(static_cast<char>(QRandomGenerator::global()->bounded(256)));
    }
    return key;
}

QByteArray SyncManager::encrypt(const QByteArray& data, const QByteArray& key)
{
    // Simple XOR encryption - sufficient for short-lived QR codes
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

SyncPayload SyncManager::generateSyncPayload(bool includeAccounts, bool includeChannels)
{
    SyncPayload payload;
    payload.version = 1;
    payload.encryptionKey = generateKey(32);
    payload.expiresAt = QDateTime::currentDateTime().addSecs(5 * 60); // 5 minutes

    // Collect accounts
    if (includeAccounts) {
        QList<AccountRecord> accounts = AccountManager::instance()->getAllAccounts();
        for (const AccountRecord& acc : accounts) {
            SyncPayload::Account syncAcc;
            syncAcc.platform = acc.platform;
            syncAcc.userId = acc.userId;
            syncAcc.username = acc.username;
            syncAcc.displayName = acc.displayName;
            syncAcc.accessToken = acc.accessToken;
            syncAcc.refreshToken = acc.refreshToken;
            syncAcc.expiresAt = acc.expiresAt;
            payload.accounts.append(syncAcc);
        }
    }

    // Collect channels
    if (includeChannels) {
        const QList<SidebarChannel>& channels = ChannelStore::instance()->channels();
        for (const SidebarChannel& ch : channels) {
            SyncPayload::Channel syncCh;
            syncCh.platform = ch.key.platform;
            syncCh.channelId = ch.key.channelId;
            syncCh.name = ch.name;
            syncCh.displayName = ch.displayName;
            syncCh.isFavorite = ch.isFavorite;
            payload.channels.append(syncCh);
        }
    }

    // Serialize to JSON
    QJsonObject json = serializePayload(payload);
    QByteArray jsonData = QJsonDocument(json).toJson(QJsonDocument::Compact);

    // Encrypt
    payload.encryptedData = encrypt(jsonData, payload.encryptionKey);

    return payload;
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
    if (!json.contains("version") || !json.contains("accounts") || !json.contains("channels")) {
        return false;
    }

    payload.version = json["version"].toInt();
    payload.expiresAt = QDateTime::fromSecsSinceEpoch(json["expires"].toInteger());

    // Parse accounts
    QJsonArray accountsArray = json["accounts"].toArray();
    for (const QJsonValue& val : accountsArray) {
        QJsonObject accObj = val.toObject();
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

QImage SyncManager::generateQRCode(const SyncPayload& payload, int size)
{
    // Create QR data: base64(key) + "|" + base64(encryptedData)
    QString qrString = payload.encryptionKey.toBase64() + "|" +
                       payload.encryptedData.toBase64();

#ifdef HAVE_QRENCODE
    QRcode* qr = QRcode_encodeString(qrString.toUtf8().constData(),
                                      0, QR_ECLEVEL_M, QR_MODE_8, 1);
    if (!qr) {
        qWarning() << "[SyncManager] Failed to generate QR code";
        return QImage();
    }

    // Calculate module size to fill requested size
    int moduleSize = size / qr->width;
    if (moduleSize < 1) moduleSize = 1;

    int imageSize = qr->width * moduleSize;
    QImage image(imageSize, imageSize, QImage::Format_RGB32);
    image.fill(Qt::white);

    for (int y = 0; y < qr->width; ++y) {
        for (int x = 0; x < qr->width; ++x) {
            if (qr->data[y * qr->width + x] & 0x01) {
                // Draw black module
                for (int py = 0; py < moduleSize; ++py) {
                    for (int px = 0; px < moduleSize; ++px) {
                        image.setPixel(x * moduleSize + px,
                                       y * moduleSize + py,
                                       qRgb(0, 0, 0));
                    }
                }
            }
        }
    }

    QRcode_free(qr);

    // Scale to exact requested size
    if (image.width() != size) {
        image = image.scaled(size, size, Qt::KeepAspectRatio, Qt::FastTransformation);
    }

    return image;
#else
    // Fallback: create a placeholder image indicating qrencode is needed
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(Qt::lightGray);

    qWarning() << "[SyncManager] QR code generation requires libqrencode";
    return image;
#endif
}

SyncPayload SyncManager::parseSyncPayload(const QByteArray& qrData)
{
    SyncPayload payload;

    // Parse: base64(key) + "|" + base64(encryptedData)
    QString qrString = QString::fromUtf8(qrData);
    int separatorPos = qrString.indexOf('|');

    if (separatorPos <= 0) {
        qWarning() << "[SyncManager] Invalid QR data format";
        return payload;
    }

    QByteArray key = QByteArray::fromBase64(qrString.left(separatorPos).toUtf8());
    QByteArray encryptedData = QByteArray::fromBase64(qrString.mid(separatorPos + 1).toUtf8());

    if (key.isEmpty() || encryptedData.isEmpty()) {
        qWarning() << "[SyncManager] Failed to decode base64 data";
        return payload;
    }

    // Decrypt
    QByteArray decrypted = decrypt(encryptedData, key);

    // Parse JSON
    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(decrypted, &error);
    if (error.error != QJsonParseError::NoError) {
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

bool SyncManager::importPayload(const SyncPayload& payload)
{
    if (!payload.isValid()) {
        emit importFailed("Invalid sync payload");
        return false;
    }

    if (payload.isExpired()) {
        emit importFailed("Sync code has expired");
        return false;
    }

    int accountsImported = 0;
    int channelsImported = 0;

    // Import accounts
    AccountDao accountDao;
    for (const SyncPayload::Account& acc : payload.accounts) {
        // Check if account already exists
        AccountRecord existing = accountDao.getAccountByUserId(acc.platform, acc.userId);
        if (existing.id > 0) {
            // Update existing account's tokens
            accountDao.updateTokens(existing.id, acc.accessToken, acc.refreshToken, acc.expiresAt);
        } else {
            // Create new account
            AccountRecord newAcc;
            newAcc.platform = acc.platform;
            newAcc.userId = acc.userId;
            newAcc.username = acc.username;
            newAcc.displayName = acc.displayName;
            newAcc.accessToken = acc.accessToken;
            newAcc.refreshToken = acc.refreshToken;
            newAcc.expiresAt = acc.expiresAt;
            newAcc.isActive = false;

            if (accountDao.insertAccount(newAcc) > 0) {
                accountsImported++;
            }
        }
    }

    // Import channels
    for (const SyncPayload::Channel& ch : payload.channels) {
        ChannelKey key(ch.platform, ch.channelId);
        if (!ChannelStore::instance()->hasChannel(key)) {
            ChannelStore::instance()->addChannel(key, ch.name, ch.displayName);
            if (ch.isFavorite) {
                ChannelStore::instance()->setFavorite(key, true);
            }
            channelsImported++;
        }
    }

    emit importCompleted(accountsImported, channelsImported);
    return true;
}
