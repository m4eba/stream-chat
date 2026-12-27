#include "account_status.h"
#include "add_account_dialog.h"
#include "kick_session_dialog.h"
#include "emotes/emote_cache.h"
#include <QTimer>
#include <QWidget>

QString accountEmotesText(int accountId)
{
    const auto status = EmoteCache::instance()->accountEmoteStatus(accountId);
    const QString count = status.count == 1 ? "1 emote" : QString("%1 emotes").arg(status.count);
    switch (status.state) {
        case AccountEmoteStatus::State::Loading: return "Loading emotes...";
        case AccountEmoteStatus::State::Loaded: return count + " loaded";
        case AccountEmoteStatus::State::NoLogin: return count + " found in your channels, log in to kick.com for all";
        case AccountEmoteStatus::State::Rejected:
            // Logins of Twitch from before StreamChat loaded emotes work for the chat only
            return AccountDao().getAccountById(accountId).platform == PlatformType::Kick
                ? "The kick.com login has expired, log in again to load emotes"
                : "This login isn't allowed to load emotes, log in once more to allow it";
        case AccountEmoteStatus::State::Failed: return "Emotes could not be loaded";
    }
    return {};
}

void signInLater(int accountId, bool forEmotes, QWidget* owner)
{
    QTimer::singleShot(0, owner, [accountId, forEmotes, owner] {
        const auto account = AccountDao().getAccountById(accountId);
        if (account.id <= 0) return;
        if (forEmotes && account.platform == PlatformType::Kick) KickSessionDialog(accountId, owner).exec();
        else AddAccountDialog(account, owner).exec();
    });
}
