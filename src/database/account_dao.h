#ifndef ACCOUNT_DAO_H
#define ACCOUNT_DAO_H

#include <QObject>
#include <QList>
#include <QColor>
#include <QDateTime>
#include <QUrl>
#include <memory>
#include "core/models/auth_state.h"
#include "core/models/platform_type.h"

struct AccountRecord {
    int id = 0;
    PlatformType platform = PlatformType::Twitch;
    QString userId;
    QString username;
    QString displayName;
    QString accessToken;
    QString refreshToken;
    QDateTime expiresAt;
    QUrl profileImageUrl;
    bool isActive = false;
    QColor color;
};

class AccountDao : public QObject {
    Q_OBJECT

public:
    explicit AccountDao(QObject* parent = nullptr);

    QList<AccountRecord> getAllAccounts();
    QList<AccountRecord> getAccountsByPlatform(PlatformType platform);
    AccountRecord getActiveAccount(PlatformType platform);
    AccountRecord getAccountById(int id);
    AccountRecord getAccountByUserId(PlatformType platform, const QString& userId);

    int insertAccount(const AccountRecord& account);
    bool updateAccount(const AccountRecord& account);
    bool setProfileImageUrl(int id, const QUrl& url);
    bool deleteAccount(int id);

    bool setActiveAccount(PlatformType platform, int accountId);
    bool updateTokens(int id, const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt);

    // The session_token cookie of kick.com, empty if there is none
    QString kickSession(int id);
    bool setKickSession(int id, const QString& token);  // An empty one removes it

    AuthenticatedAuthStatePtr toAuthState(const AccountRecord& record);

signals:
    void accountsChanged();
    void activeAccountChanged(PlatformType platform);
};

#endif // ACCOUNT_DAO_H
