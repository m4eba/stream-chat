#include "core/network_urls.h"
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

void AccountManager::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

AccountManager::AccountManager(QObject* parent)
    : AccountManager(new AccountDao(), new TwitchAuthProvider(), new KickAuthProvider(), parent)
{
}

AccountManager::AccountManager(AccountDao* accounts, AuthProvider* twitchAuth,
                               AuthProvider* kickAuth, QObject* parent)
    : QObject(parent), m_accountDao(accounts), m_twitchAuth(twitchAuth), m_kickAuth(kickAuth)
{
    m_accountDao->setParent(this);
    m_twitchAuth->setParent(this);
    m_kickAuth->setParent(this);
    if (auto* twitch = qobject_cast<TwitchAuthProvider*>(m_twitchAuth)) {
        twitch->setClientId(SettingsManager::instance()->twitchClientId());
        twitch->setClientSecret(SettingsManager::instance()->twitchClientSecret());
        twitch->setRedirectUri(apiProxyBaseUrl() + "/twitch/callback");
    }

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

    for (auto* provider : {m_twitchAuth, m_kickAuth})
        connect(provider, &AuthProvider::refreshRejected, this, &AccountManager::onRefreshRejected);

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
    for (const auto& account : m_accountDao->getAllAccounts()) {
        const auto state = m_accountDao->toAuthState(account);
        if (state->needsRefresh() && !account.refreshToken.isEmpty() && getAuthProvider(account.platform))
            m_refreshQueue[account.platform].enqueue(account.id);
    }
    for (const auto platform : m_refreshQueue.keys()) processNextRefresh(platform);
}

void AccountManager::processNextRefresh(PlatformType platform)
{
    if (m_pendingRefresh.contains(platform)) return;
    auto* provider = getAuthProvider(platform);
    if (!provider) return;
    auto& queue = m_refreshQueue[platform];
    while (!queue.isEmpty()) {
        const auto account = m_accountDao->getAccountById(queue.dequeue());
        if (account.id <= 0 || account.refreshToken.isEmpty()) continue;
        m_pendingRefresh[platform] = account.id;
        provider->refreshAccessToken(account.refreshToken);
        return;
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
        if (!m_accountDao->updateAccount(updated)) return false;
        m_rejectedLogins.remove(updated.id);
        if (updated.accessToken != existing.accessToken) {
            if (updated.isActive) m_authStates[updated.platform] = m_accountDao->toAuthState(updated);
            emit authStateChanged(updated.platform);  // Open chats take over the new token
        }
        return true;
    } else {
        return m_accountDao->insertAccount(account) > 0;
    }
}

bool AccountManager::setProfileImageUrl(int accountId, const QUrl& url)
{
    return m_accountDao->setProfileImageUrl(accountId, url);
}

bool AccountManager::setKickSession(int accountId, const QString& token)
{
    return m_accountDao->setKickSession(accountId, token);
}

bool AccountManager::deleteAccount(int accountId)
{
    AccountRecord account = m_accountDao->getAccountById(accountId);
    if (account.id <= 0) {
        return false;
    }

    bool result = m_accountDao->deleteAccount(accountId);
    if (result) m_rejectedLogins.remove(accountId);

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

    const auto account = getActiveAccount(platform);
    if (account.id <= 0 || account.refreshToken.isEmpty()) return;
    if (m_pendingRefresh.value(platform, 0) == account.id ||
        m_refreshQueue[platform].contains(account.id)) return;
    m_refreshQueue[platform].enqueue(account.id);
    processNextRefresh(platform);
}

void AccountManager::onTokenRefreshed(const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt)
{
    AuthProvider* sender = qobject_cast<AuthProvider*>(QObject::sender());
    if (!sender) return;

    PlatformType platform = sender->platform();

    if (m_pendingRefresh.contains(platform)) {
        const int accountId = m_pendingRefresh.take(platform);
        const auto account = m_accountDao->getAccountById(accountId);
        const QString newRefreshToken = refreshToken.isEmpty() ? account.refreshToken : refreshToken;
        if (!accessToken.isEmpty() && expiresAt.isValid() && account.id > 0 &&
            m_accountDao->updateTokens(accountId, accessToken, newRefreshToken, expiresAt)) {
            m_rejectedLogins.remove(accountId);
            if (getActiveAccount(platform).id == accountId)
                m_authStates[platform] = m_accountDao->toAuthState(m_accountDao->getAccountById(accountId));
            emit authStateChanged(platform);
        }
        processNextRefresh(platform);
    }
}

void AccountManager::onTokenValidated(bool valid, const QString& userId, const QString& username)
{
    Q_UNUSED(valid)
    Q_UNUSED(userId)
    Q_UNUSED(username)
    // Token validation response - can be used for initial login flow
}

bool AccountManager::isLoginExpired(int accountId) const
{
    if (m_rejectedLogins.contains(accountId)) return true;
    const auto account = m_accountDao->getAccountById(accountId);
    return account.id > 0 && account.refreshToken.isEmpty() && account.expiresAt.toSecsSinceEpoch() > 0 &&
           account.expiresAt < QDateTime::currentDateTime();
}

void AccountManager::onRefreshRejected()
{
    const auto* provider = qobject_cast<AuthProvider*>(sender());
    const int accountId = provider ? m_pendingRefresh.value(provider->platform()) : 0;
    if (accountId > 0) m_rejectedLogins.insert(accountId);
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
        qCDebug(lcAuth) << "Cleared pending refresh for account ID:" << accountId;
    }

    // Emit signal so UI can notify user that re-authentication may be needed
    processNextRefresh(platform);
    emit authStateChanged(platform);
}
