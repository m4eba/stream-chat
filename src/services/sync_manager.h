#ifndef SYNC_MANAGER_H
#define SYNC_MANAGER_H

#include <QObject>
#include <QByteArray>
#include <QImage>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonArray>
#include "core/models/platform_type.h"

/**
 * Sync payload structure for transferring accounts and channels to mobile.
 */
struct SyncPayload {
    int version = 1;
    QByteArray encryptionKey;  // Legacy QR obfuscation key, embedded in the same QR code
    QByteArray encryptedData;  // Legacy XOR-obfuscated JSON payload
    QDateTime expiresAt;       // Expiration time (5 minutes from creation)

    // Decrypted content (after parsing)
    struct Account {
        PlatformType platform;
        QString userId;
        QString username;
        QString displayName;
        QString accessToken;
        QString refreshToken;
        QDateTime expiresAt;
    };

    struct Channel {
        PlatformType platform;
        QString channelId;
        QString name;
        QString displayName;
        bool isFavorite;
    };

    QList<Account> accounts;
    QList<Channel> channels;

    bool isValid() const { return version == 1 && encryptionKey.size() == 32 &&
        !encryptedData.isEmpty() && encryptedData.size() <= 256 * 1024 && expiresAt.isValid(); }
    bool isExpired() const { return !expiresAt.isValid() || QDateTime::currentDateTime() >= expiresAt; }
};

/**
 * Manages sync operations between desktop and mobile apps.
 *
 * Desktop usage:
 * - generateSyncPayload() to create encrypted payload
 * - generateQRCode() to create QR image for scanning
 *
 * Mobile usage:
 * - parseSyncPayload() to decode scanned QR data
 * - importPayload() to import accounts and channels
 */
class SyncManager : public QObject {
    Q_OBJECT

public:
    static SyncManager* instance();

    // Desktop: Generate sync data
    SyncPayload generateSyncPayload(bool includeAccounts = true,
                                     bool includeChannels = true);

    // Desktop: Generate QR code image from payload
    QImage generateQRCode(const SyncPayload& payload, int size = 300);

    // Mobile: Parse QR code data back to payload
    static SyncPayload parseSyncPayload(const QByteArray& qrData);

    // Mobile: Import payload data into app
    bool importPayload(const SyncPayload& payload);

    // Get statistics for UI
    int accountCount() const;
    int channelCount() const;

signals:
    void importCompleted(int accountsImported, int channelsImported);
    void importFailed(const QString& error);

private:
    explicit SyncManager(QObject* parent = nullptr);

    // Encryption helpers
    static QByteArray generateKey(int length = 32);
    static QByteArray encrypt(const QByteArray& data, const QByteArray& key);
    static QByteArray decrypt(const QByteArray& data, const QByteArray& key);

    // JSON serialization
    static QJsonObject serializePayload(const SyncPayload& payload);
    static bool deserializePayload(const QJsonObject& json, SyncPayload& payload);

    static SyncManager* s_instance;
};

#endif // SYNC_MANAGER_H
