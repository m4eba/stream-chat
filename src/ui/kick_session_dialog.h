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
    void save(const QString& token);
    void openBrowser();

    int m_accountId;
    QPushButton* m_browserButton;
    QLabel* m_status;
    QLineEdit* m_tokenEdit;
    KickBrowserLogin* m_login = nullptr;
};

#endif // KICK_SESSION_DIALOG_H
