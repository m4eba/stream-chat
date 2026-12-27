#include "emote_cache.h"
#include <QMutexLocker>

namespace {
constexpr int ACCOUNT_EMOTES_MAX_AGE_SECONDS = 600;
}

void EmoteCache::setAccounts(const QList<AccountRecord>& accounts)
{
    QSet<int> known;
    QList<int> changed;
    bool needsCheck = false;
    for (const auto& account : accounts) {
        const bool isKick = account.platform == PlatformType::Kick;
        const QString token = isKick ? AccountDao().kickSession(account.id) : account.accessToken;
        if (!isKick && (account.platform != PlatformType::Twitch || account.userId.isEmpty() || token.isEmpty()))
            continue;
        known.insert(account.id);

        QMutexLocker locker(&m_mutex);
        const bool isNew = !m_accountEmotes.contains(account.id);
        auto& entry = m_accountEmotes[account.id];
        const QString kickName = account.username.isEmpty() ? account.displayName : account.username;
        if (!isNew && entry.accessToken == token && (!isKick || entry.username == kickName)) continue;
        entry.platform = account.platform;
        entry.userId = account.userId;
        entry.accessToken = token;
        if (isKick) {
            entry.username = kickName;
            entry.needsSignIn = true;  // Until the login has worked
            entry.isRejected = false;
            entry.loadedAt = {};
        }
        if (token.isEmpty()) {
            entry.sections = m_kickSubscriptions->sections(entry.username);
            entry.loading = false;
            needsCheck = true;
        } else {
            fetchAccountEmotes(entry);
        }
        changed.append(account.id);
    }

    {
        QMutexLocker locker(&m_mutex);
        m_accountEmotes.removeIf([&known](const auto& entry) { return !known.contains(entry.key()); });
        QStringList kickUsers;
        for (const auto& account : std::as_const(m_accountEmotes))
            if (account.platform == PlatformType::Kick) kickUsers.append(account.username);
        m_kickSubscriptions->keepUsers(kickUsers);
    }
    if (needsCheck) checkKickSubscriptions();
    for (const int accountId : std::as_const(changed)) emit accountEmotesChanged(accountId);
}

void EmoteCache::setKickChannels(const QStringList& names)
{
    if (m_kickChannels == names) return;
    m_kickChannels = names;
    checkKickSubscriptions();
}

// For the accounts whose emotes Kick doesn't list
void EmoteCache::checkKickSubscriptions(const QString& openChannel)
{
    QStringList usernames;
    {
        QMutexLocker locker(&m_mutex);
        for (const auto& account : std::as_const(m_accountEmotes))
            if (account.platform == PlatformType::Kick && account.needsSignIn && !account.loading)
                usernames.append(account.username);
    }
    for (const QString& username : usernames) m_kickSubscriptions->check(username, m_kickChannels, openChannel);
}

void EmoteCache::onKickSubscriptionsChanged(const QString& username)
{
    QList<int> changed;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_accountEmotes.begin(); it != m_accountEmotes.end(); ++it) {
            if (it->platform != PlatformType::Kick || !it->needsSignIn ||
                it->username.compare(username, Qt::CaseInsensitive) != 0) continue;
            it->sections = m_kickSubscriptions->sections(username);
            changed.append(it.key());
        }
    }
    for (const int accountId : changed) emit accountEmotesChanged(accountId);
}

bool EmoteCache::mayUse(const Emote& emote, const QString& channelId, int accountId) const
{
    QMutexLocker locker(&m_mutex);
    return !isLocked(emote, channelId, accountId);
}

bool EmoteCache::isLocked(const Emote& emote, const QString& channelId, int accountId) const
{
    if (emote.provider() != EmoteProvider::Kick || !m_kickProvider->isSubscriberOnly(emote)) return false;
    const auto account = m_accountEmotes.constFind(accountId);
    if (account == m_accountEmotes.constEnd()) return false;
    for (const auto& section : account->sections) if (section.emotes.contains(emote)) return false;
    if (account->needsSignIn) return m_kickSubscriptions->isLocked(account->username, channelId);
    // Channels are named like their owner, but with - for _
    const auto normalized = [](QString name) { return name.toLower().replace('_', '-'); };
    return normalized(channelId) != normalized(account->username);
}

void EmoteCache::refreshAccountEmotes(int accountId, const QString& openChannel)
{
    checkKickSubscriptions(openChannel);
    QMutexLocker locker(&m_mutex);
    const auto entry = m_accountEmotes.find(accountId);
    if (entry == m_accountEmotes.end() || entry->loading) return;
    // A login of kick.com may only have failed for now
    if (entry->needsSignIn && (entry->platform != PlatformType::Kick || entry->accessToken.isEmpty() || entry->isRejected))
        return;
    if (entry->loadedAt.isValid() &&
        entry->loadedAt.secsTo(QDateTime::currentDateTimeUtc()) < ACCOUNT_EMOTES_MAX_AGE_SECONDS) return;
    fetchAccountEmotes(*entry);
}

QList<EmoteSection> EmoteCache::accountEmotes(int accountId) const
{
    QMutexLocker locker(&m_mutex);
    return m_accountEmotes.value(accountId).sections;
}

bool EmoteCache::accountNeedsSignIn(int accountId) const
{
    QMutexLocker locker(&m_mutex);
    const auto account = m_accountEmotes.value(accountId);
    return account.needsSignIn && !account.loading;
}

AccountEmoteStatus EmoteCache::accountEmoteStatus(int accountId) const
{
    using State = AccountEmoteStatus::State;
    QMutexLocker locker(&m_mutex);
    const auto entry = m_accountEmotes.constFind(accountId);
    if (entry == m_accountEmotes.constEnd()) return {State::Rejected, 0};  // Has no usable login
    int count = 0;
    for (const auto& section : entry->sections) count += section.emotes.size();
    const bool hasLoaded = entry->loadedAt.isValid() && !entry->needsSignIn;
    if (entry->loading && !hasLoaded) return {State::Loading, count};
    if (entry->platform == PlatformType::Kick && entry->accessToken.isEmpty()) return {State::NoLogin, count};
    if (entry->isRejected) return {State::Rejected, count};
    return {hasLoaded ? State::Loaded : State::Failed, count};
}

void EmoteCache::fetchAccountEmotes(AccountEmotes& account)
{
    account.loading = true;
    if (account.platform == PlatformType::Kick) m_kickProvider->fetchUserEmotes(account.accessToken);
    else m_twitchProvider->fetchUserEmotes(account.userId, account.accessToken);
}

// Replies carry the token they were requested with, so one that arrives after
// the token changed matches no account and is ignored.
void EmoteCache::onUserEmotesLoaded(const QString& accessToken, const QList<EmoteSection>& sections)
{
    QList<int> changed;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_accountEmotes.begin(); it != m_accountEmotes.end(); ++it) {
            if (it->accessToken != accessToken) continue;
            it->sections = sections;
            it->loadedAt = QDateTime::currentDateTimeUtc();
            it->loading = false;
            it->needsSignIn = false;
            it->isRejected = false;
            changed.append(it.key());
        }
    }
    for (const int accountId : changed) emit accountEmotesChanged(accountId);
}

void EmoteCache::onUserEmotesFailed(const QString& accessToken, bool needsSignIn)
{
    QList<int> changed;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_accountEmotes.begin(); it != m_accountEmotes.end(); ++it) {
            if (it->accessToken != accessToken) continue;
            it->loading = false;
            if (it->platform != PlatformType::Kick || needsSignIn) it->needsSignIn = needsSignIn;
            it->isRejected = needsSignIn;
            if (it->platform == PlatformType::Kick && it->needsSignIn)
                it->sections = m_kickSubscriptions->sections(it->username);
            changed.append(it.key());
        }
    }
    checkKickSubscriptions();
    for (const int accountId : changed) emit accountEmotesChanged(accountId);
}
