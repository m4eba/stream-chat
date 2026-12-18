#include "sync_manager.h"
#include "account_manager.h"
#include "channel_store.h"
#include "core/color_utils.h"

SyncManager* SyncManager::instance()
{
    static auto* manager = new SyncManager;
    return manager;
}

SyncManager::SyncManager(QObject* parent)
    : QObject(parent)
{
}

SyncPayload SyncManager::createPayload(bool includeAccounts) const
{
    SyncPayload payload;
    payload.expiresAt = QDateTime::currentDateTime().addSecs(SyncPayload::VALID_SECS);
    if (includeAccounts) {
        for (const AccountRecord& account : AccountManager::instance()->getAllAccounts()) {
            payload.accounts.append({account.platform, account.userId, account.username, account.displayName,
                                     account.accessToken, account.refreshToken, account.expiresAt});
        }
    }
    for (const SidebarChannel& channel : ChannelStore::instance()->channels()) {
        payload.channels.append({channel.key.platform, channel.key.channelId, channel.name,
                                 channel.displayName, channel.profileImageUrl, channel.isFavorite});
    }
    return payload;
}

void SyncManager::importData(const QByteArray& data)
{
    const SyncPayload payload = SyncPayload::fromData(data);
    if (!payload.isValid()) {
        emit importFailed("The code could not be read. Update StreamChat on both devices and try again.");
        return;
    }
    if (payload.isExpired()) {
        emit importFailed("The code has expired. Show a new one on your desktop.");
        return;
    }

    int accountsImported = 0;
    for (const SyncPayload::Account& account : payload.accounts) {
        if (importAccount(account)) ++accountsImported;
    }

    int channelsImported = 0;
    auto* store = ChannelStore::instance();
    for (const SyncPayload::Channel& channel : payload.channels) {
        const ChannelKey key(channel.platform, channel.channelId);
        if (store->hasChannel(key)) continue;
        store->addChannel(key, channel.name, channel.displayName, channel.profileImageUrl);
        if (channel.isFavorite) store->setFavorite(key, true);
        ++channelsImported;
    }
    emit importCompleted(accountsImported, channelsImported);
}

// Returns whether the account is new
bool SyncManager::importAccount(const SyncPayload::Account& account)
{
    auto* manager = AccountManager::instance();
    AccountRecord record;
    bool isNew = true;
    QList<QColor> colors;
    for (const AccountRecord& existing : manager->getAllAccounts()) {
        colors.append(existing.color);
        if (existing.platform != account.platform || existing.userId != account.userId) continue;
        record = existing;
        isNew = false;
    }
    if (isNew) {
        record.platform = account.platform;
        record.userId = account.userId;
        record.username = account.username;
        record.displayName = account.displayName;
        record.isActive = false;
        record.color = ColorUtils::generateDistinctiveColor(colors);
    }
    record.accessToken = account.accessToken;
    record.refreshToken = account.refreshToken;
    record.expiresAt = account.expiresAt;
    if (!manager->saveAccount(record)) return false;

    if (manager->getActiveAccount(account.platform).id <= 0) {
        for (const AccountRecord& saved : manager->getAccountsForPlatform(account.platform)) {
            if (saved.userId == account.userId) manager->setActiveAccount(saved.platform, saved.id);
        }
    }
    return isNew;
}
