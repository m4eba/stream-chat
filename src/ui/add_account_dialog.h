#ifndef ADD_ACCOUNT_DIALOG_H
#define ADD_ACCOUNT_DIALOG_H

#include <QDialog>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QNetworkAccessManager>
#include <functional>
#include "core/models/platform_type.h"
#include "database/account_dao.h"

class LoginCallbackServer;

class AddAccountDialog : public QDialog {
    Q_OBJECT

public:
    explicit AddAccountDialog(QWidget* parent = nullptr);
    AddAccountDialog(const AccountRecord& account, QWidget* parent);  // Signs in to this account again

signals:
    void accountAdded();

private slots:
    void onPlatformSelected(PlatformType platform);
    void onConnectClicked();
    void onCopyUrlClicked();
    void onBackClicked();

private:
    void setupUi();
    void setupPlatformPage();
    void setupOAuthPage();
    void showStatus(const QString& text, const QString& color);
    void startLogin(const std::function<void()>& urlReady);
    void endLogin();
    void failLogin(const QString& message);
    QNetworkReply* post(const QString& path, const QJsonObject& body);  // To the proxy's routes of the platform
    void redeemCode(const QString& code);
    void saveAccount(const QJsonObject& authData);

    QStackedWidget* m_stackedWidget;

    // Platform selection page
    QWidget* m_platformPage;
    QPushButton* m_twitchButton;
    QPushButton* m_kickButton;

    // OAuth page
    QWidget* m_oauthPage;
    QLabel* m_platformIcon;
    QLabel* m_titleLabel;
    QLabel* m_descriptionLabel;
    QLabel* m_statusLabel;
    QPushButton* m_connectButton;
    QPushButton* m_copyUrlButton;
    QPushButton* m_backButton;

    AccountRecord m_reauthenticate;  // Without an ID when adding an account
    PlatformType m_selectedPlatform;
    QString m_authUrl;
    QString m_state;
    LoginCallbackServer* m_callbackServer = nullptr;  // While a login is running
    QNetworkAccessManager* m_networkManager;
};

#endif // ADD_ACCOUNT_DIALOG_H
