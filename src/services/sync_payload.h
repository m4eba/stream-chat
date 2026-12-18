#ifndef SYNC_PAYLOAD_H
#define SYNC_PAYLOAD_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QStringList>
#include <QUrl>
#include "core/models/platform_type.h"

/**
 * Channels and logins on their way from the desktop to the phone.
 * The data is not encrypted: whoever sees the codes can read it.
 */
struct SyncPayload {
    static constexpr int VALID_SECS = 5 * 60;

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
        QUrl profileImageUrl;
        bool isFavorite = false;
    };

    QDateTime expiresAt;
    QList<Account> accounts;
    QList<Channel> channels;

    bool isValid() const { return expiresAt.isValid(); }
    bool isExpired() const { return !expiresAt.isValid() || QDateTime::currentDateTime() >= expiresAt; }

    QByteArray toData() const;
    static SyncPayload fromData(const QByteArray& data);  // Invalid if the data is not understood
};

// Splits data into the texts of several QR codes, each easy to scan from a screen
QStringList splitIntoSyncCodes(const QByteArray& data);

/**
 * Puts scanned codes together again, in any order.
 */
class SyncCodeReader {
public:
    // Returns false if the text is not a sync code
    bool add(const QString& code);

    int received() const { return int(m_parts.size()); }
    int total() const { return m_total; }
    bool isComplete() const { return m_total > 0 && received() == m_total; }
    QByteArray data() const;

private:
    QString m_id;
    int m_total = 0;
    QMap<int, QByteArray> m_parts;
};

#endif // SYNC_PAYLOAD_H
