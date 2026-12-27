#ifndef KICK_SESSION_DIALOG_H
#define KICK_SESSION_DIALOG_H

#include <QDialog>

class KickBrowserLogin;
class QLabel;
class QLineEdit;
class QPushButton;

// Takes the login of kick.com that lists the emotes an account is subscribed to
class KickSessionDialog : public QDialog {
    Q_OBJECT

public:
    explicit KickSessionDialog(int accountId, QWidget* parent = nullptr);

    // From what was copied: the value of the cookie, also with its name. Empty if it can't be one
    static QString tokenFrom(const QString& text);

private:
    // Saves the login unless Kick says that it is no good or somebody else's
    void check(const QString& token);
    void save(const QString& token);
    void showStatus(const QString& text, bool isBusy);
    void openBrowser();
    void updateEmotesStatus();

    int m_accountId;
    QString m_name;  // Of the account
    QString m_userId;
    QLabel* m_emotesStatus;
    QPushButton* m_browserButton;
    QLabel* m_status;
    QLineEdit* m_tokenEdit;
    QPushButton* m_saveButton;
    KickBrowserLogin* m_login = nullptr;
};

#endif // KICK_SESSION_DIALOG_H
