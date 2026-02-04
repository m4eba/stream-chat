#include "account_manager.h"
#include "core/logging.h"
#include "settings_manager.h"

AccountManager* AccountManager::s_instance = nullptr;

AccountManager* AccountManager::instance()
{
    if (!s_instance) {
        s_instance = new AccountManager();
    }
    return s_instance;
}

AccountManager::AccountManager(QObject* parent)
    : QObject(parent)
    , m_accountDao(new AccountDao(this))
    , m_twitchAuth(new TwitchAuthProvider(this))
    , m_kickAuth(new KickAuthProvider(this))
{
    // Configure Twitch auth
    m_twitchAuth->setClientId(SettingsManager::instance()->twitchClientId());
    m_twitchAuth->setClientSecret(SettingsManager::instance()->twitchClientSecret());
    m_twitchAuth->setRedirectUri("http://localhost:3000/auth/callback");

    connect(m_twitchAuth, &TwitchAuthProvider::tokenRefreshed,
            this, &AccountManager::onTokenRefreshed);
    connect(m_twitchAuth, &TwitchAuthProvider::tokenValidated,
            this, &AccountManager::onTokenValidated);
    connect(m_twitchAuth, &TwitchAuthProvider::errorOccurred,
            this, &AccountManager::onTokenRefreshError);
    connect(m_kickAuth, &KickAuthProvider::tokenRefreshed,
            this, &AccountManager::onTokenRefreshed);
    connect(m_kickAuth, &KickAuthProvider::tokenValidated,
            this, &AccountManager::onTokenValidated);
    connect(m_kickAuth, &KickAuthProvider::errorOccurred,
            this, &AccountManager::onTokenRefreshError);

    connect(m_accountDao, &AccountDao::accountsChanged,
            this, &AccountManager::accountsChanged);
    connect(m_accountDao, &AccountDao::activeAccountChanged,
            this, &AccountManager::activeAccountChanged);

    loadAccounts();
}

void AccountManager::loadAccounts()
{
    // Load active accounts for each platform
    for (PlatformType platform : {PlatformType::Twitch, PlatformType::Kick, PlatformType::YouTube}) {
        AccountRecord active = m_accountDao->getActiveAccount(platform);
        if (active.id > 0) {
            m_authStates[platform] = m_accountDao->toAuthState(active);
        } else {
            m_authStates[platform] = std::make_shared<AnonymousAuthState>(platform);
        }
    }

    // Refresh tokens for all accounts that need it
    refreshAllExpiredTokens();
}

void AccountManager::refreshAllExpiredTokens()
{
    QList<AccountRecord> allAccounts = m_accountDao->getAllAccounts();
    for (const AccountRecord& account : allAccounts) {
        auto authState = m_accountDao->toAuthState(account);
        if (authState->isExpired() || authState->needsRefresh()) {
            // Store in pending refresh with account ID
            if (!m_pendingRefresh.contains(account.platform)) {
                m_pendingRefresh[account.platform] = account.id;
                m_pendingAccountRefresh[account.id] = account;

                AuthProvider* provider = getAuthProvider(account.platform);
                if (provider) {
                    qCDebug(lcAuth) << "Refreshing expired token for account:" << account.username;
                    provider->refreshAccessToken(account.refreshToken);
                }
            }
        }
    }
}

QList<AccountRecord> AccountManager::getAllAccounts()
{
    return m_accountDao->getAllAccounts();
}

QList<AccountRecord> AccountManager::getAccountsForPlatform(PlatformType platform)
{
    return m_accountDao->getAccountsByPlatform(platform);
}

AccountRecord AccountManager::getActiveAccount(PlatformType platform)
{
    return m_accountDao->getActiveAccount(platform);
}

bool AccountManager::saveAccount(const AccountRecord& account)
{
    AccountRecord existing = m_accountDao->getAccountByUserId(account.platform, account.userId);

    if (existing.id > 0) {
        AccountRecord updated = account;
        updated.id = existing.id;
        return m_accountDao->updateAccount(updated);
    } else {
        return m_accountDao->insertAccount(account) > 0;
    }
}

bool AccountManager::deleteAccount(int accountId)
{
    AccountRecord account = m_accountDao->getAccountById(accountId);
    if (account.id <= 0) {
        return false;
    }

    bool result = m_accountDao->deleteAccount(accountId);

    if (result && account.isActive) {
        m_authStates[account.platform] = std::make_shared<AnonymousAuthState>(account.platform);
        emit authStateChanged(account.platform);
    }

    return result;
}

bool AccountManager::setActiveAccount(PlatformType platform, int accountId)
{
    bool result = m_accountDao->setActiveAccount(platform, accountId);

    if (result) {
        if (accountId > 0) {
            AccountRecord account = m_accountDao->getAccountById(accountId);
            m_authStates[platform] = m_accountDao->toAuthState(account);
        } else {
            m_authStates[platform] = std::make_shared<AnonymousAuthState>(platform);
        }
        emit authStateChanged(platform);
    }

    return result;
}

AuthStatePtr AccountManager::getAuthState(PlatformType platform)
{
    if (!m_authStates.contains(platform)) {
        m_authStates[platform] = std::make_shared<AnonymousAuthState>(platform);
    }

    // Check if token needs refresh
    auto state = m_authStates[platform];
    if (state && state->isAuthenticated()) {
        auto authState = std::dynamic_pointer_cast<AuthenticatedAuthState>(state);
        if (authState && (authState->isExpired() || authState->needsRefresh())) {
            refreshTokenIfNeeded(platform);
        }
    }

    return m_authStates[platform];
}

bool AccountManager::hasActiveAccount(PlatformType platform)
{
    AuthStatePtr state = getAuthState(platform);
    return state && state->isAuthenticated();
}

AuthProvider* AccountManager::getAuthProvider(PlatformType platform)
{
    switch (platform) {
        case PlatformType::Twitch:
            return m_twitchAuth;
        case PlatformType::Kick:
            return m_kickAuth;
        case PlatformType::YouTube:
            return nullptr; // Not implemented
    }
    return nullptr;
}

void AccountManager::refreshTokenIfNeeded(PlatformType platform)
{
    AuthStatePtr state = m_authStates.value(platform);
    if (!state || !state->isAuthenticated()) {
        return;
    }

    auto authState = std::dynamic_pointer_cast<AuthenticatedAuthState>(state);
    if (!authState) {
        return;
    }

    if (m_pendingRefresh.contains(platform)) {
        return; // Already refreshing
    }

    AccountRecord account = getActiveAccount(platform);
    m_pendingRefresh[platform] = account.id;

    AuthProvider* provider = getAuthProvider(platform);
    if (provider) {
        qCDebug(lcAuth) << "Refreshing token for account:" << account.username;
        provider->refreshAccessToken(authState->refreshToken());
    } else {
        m_pendingRefresh.remove(platform);
    }
}

void AccountManager::onTokenRefreshed(const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt)
{
    AuthProvider* sender = qobject_cast<AuthProvider*>(QObject::sender());
    if (!sender) return;

    PlatformType platform = sender->platform();

    if (m_pendingRefresh.contains(platform)) {
        int accountId = m_pendingRefresh.take(platform);
        m_accountDao->updateTokens(accountId, accessToken, refreshToken, expiresAt);

        // Update in-memory state
        auto state = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authStates[platform]);
        if (state) {
            state->setAccessToken(accessToken);
            state->setRefreshToken(refreshToken);
            state->setExpiresAt(expiresAt);
        }

        qCDebug(lcAuth) << "Token refreshed for account ID:" << accountId;
        emit authStateChanged(platform);
    }
}

void AccountManager::onTokenValidated(bool valid, const QString& userId, const QString& username)
{
    Q_UNUSED(valid)
    Q_UNUSED(userId)
    Q_UNUSED(username)
    // Token validation response - can be used for initial login flow
}

void AccountManager::onTokenRefreshError(const QString& error)
{
    AuthProvider* sender = qobject_cast<AuthProvider*>(QObject::sender());
    if (!sender) return;

    PlatformType platform = sender->platform();
    qCWarning(lcAuth) << "Token refresh failed for platform" << static_cast<int>(platform) << ":" << error;

    // Clear pending refresh state so it can be retried
    if (m_pendingRefresh.contains(platform)) {
        int accountId = m_pendingRefresh.take(platform);
        m_pendingAccountRefresh.remove(accountId);
        qCDebug(lcAuth) << "Cleared pending refresh for account ID:" << accountId;
    }

    // Emit signal so UI can notify user that re-authentication may be needed
    emit authStateChanged(platform);
}
