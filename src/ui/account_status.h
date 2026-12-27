#ifndef ACCOUNT_STATUS_H
#define ACCOUNT_STATUS_H

#include <QString>

class QWidget;

// Whether the emotes of an account can be used, and what is missing if not
QString accountEmotesText(int accountId);

// Opens the login of an account, or the one its emotes need, once the caller is
// done: whatever was clicked may be replaced while the dialog is open
void signInLater(int accountId, bool forEmotes, QWidget* owner);

#endif // ACCOUNT_STATUS_H
