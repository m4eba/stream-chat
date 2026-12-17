#include "emote_cache.h"
#include <QMutexLocker>

namespace {
constexpr int ACCOUNT_EMOTES_MAX_AGE_SECONDS = 600;
}

void EmoteCache::setAccounts(const QList<AccountRecord>& accounts)
{
    QSet<int> known;
    for (const auto& account : accounts) {
        if (account.platform != PlatformType::Twitch || account.userId.isEmpty() || account.accessToken.isEmpty())
            continue;
        known.insert(account.id);

        QMutexLocker locker(&m_mutex);
        auto& entry = m_accountEmotes[account.id];
        if (entry.accessToken == account.accessToken) continue;
        entry.userId = account.userId;
        entry.accessToken = account.accessToken;
        fetchAccountEmotes(entry);
    }

    QMutexLocker locker(&m_mutex);
    m_accountEmotes.removeIf([&known](const auto& entry) { return !known.contains(entry.key()); });
}

void EmoteCache::refreshAccountEmotes(int accountId)
{
    QMutexLocker locker(&m_mutex);
    const auto entry = m_accountEmotes.find(accountId);
    if (entry == m_accountEmotes.end() || entry->loading || entry->needsSignIn) return;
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
    return m_accountEmotes.value(accountId).needsSignIn;
}

void EmoteCache::fetchAccountEmotes(AccountEmotes& account)
{
    account.loading = true;
    m_twitchProvider->fetchUserEmotes(account.userId, account.accessToken);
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
            it->needsSignIn = needsSignIn;
            changed.append(it.key());
        }
    }
    for (const int accountId : changed) emit accountEmotesChanged(accountId);
}
