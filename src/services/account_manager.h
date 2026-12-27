#ifndef ACCOUNT_MANAGER_H
#define ACCOUNT_MANAGER_H

#include <QObject>
#include <QHash>
#include <QQueue>
#include <QSet>
#include "core/models/auth_state.h"
#include "core/models/platform_type.h"
#include "database/account_dao.h"
#include "providers/auth_provider.h"
#include "providers/twitch/twitch_auth_provider.h"
#include "providers/kick/kick_auth_provider.h"

class AccountManager : public QObject {
    Q_OBJECT

public:
    static AccountManager* instance();
    // Deletes the shared instance. Must run before QApplication is destroyed,
    // because the HTTP threads of the auth providers still use it.
    static void shutdown();
    // Takes ownership of dependencies; allows isolated service instances.
    AccountManager(AccountDao* accounts, AuthProvider* twitchAuth, AuthProvider* kickAuth,
                   QObject* parent = nullptr);

    // Account management
    QList<AccountRecord> getAllAccounts();
    QList<AccountRecord> getAccountsForPlatform(PlatformType platform);
    AccountRecord getActiveAccount(PlatformType platform);

    bool saveAccount(const AccountRecord& account);
    bool setProfileImageUrl(int accountId, const QUrl& url);
    bool setKickSession(int accountId, const QString& token);
    bool deleteAccount(int accountId);
    bool setActiveAccount(PlatformType platform, int accountId);
    // The user has to log in again. authStateChanged tells when this changes
    bool isLoginExpired(int accountId) const;

    // Auth state
    AuthStatePtr getAuthState(PlatformType platform);
    bool hasActiveAccount(PlatformType platform);

    // Auth providers
    AuthProvider* getAuthProvider(PlatformType platform);

    // Refresh tokens if needed
    void refreshTokenIfNeeded(PlatformType platform);

signals:
    void accountsChanged();
    void activeAccountChanged(PlatformType platform);
    void authStateChanged(PlatformType platform);

private slots:
    void onTokenRefreshed(const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt);
    void onTokenValidated(bool valid, const QString& userId, const QString& username);
    void onTokenRefreshError(const QString& error);
    void onRefreshRejected();

private:
    explicit AccountManager(QObject* parent = nullptr);
    void loadAccounts();
    void refreshAllExpiredTokens();
    void processNextRefresh(PlatformType platform);

    static AccountManager* s_instance;
    AccountDao* m_accountDao;

    AuthProvider* m_twitchAuth;
    AuthProvider* m_kickAuth;

    QHash<PlatformType, AuthStatePtr> m_authStates;
    QHash<PlatformType, int> m_pendingRefresh;
    QHash<PlatformType, QQueue<int>> m_refreshQueue;
    QSet<int> m_rejectedLogins;
};

#endif // ACCOUNT_MANAGER_H
