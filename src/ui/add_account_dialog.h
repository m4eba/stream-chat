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
#include "core/models/platform_type.h"

class AddAccountDialog : public QDialog {
    Q_OBJECT

public:
    explicit AddAccountDialog(QWidget* parent = nullptr);

signals:
    void accountAdded();

private slots:
    void onPlatformSelected(PlatformType platform);
    void onConnectClicked();
    void onCopyUrlClicked();
    void onBackClicked();
    void checkOAuthStatus();

private:
    void setupUi();
    void setupPlatformPage();
    void setupOAuthPage();
    void startOAuth();

    QStackedWidget* m_stackedWidget;

    // Platform selection page
    QWidget* m_platformPage;
    QPushButton* m_twitchButton;
    QPushButton* m_kickButton;
    QPushButton* m_youtubeButton;

    // OAuth page
    QWidget* m_oauthPage;
    QLabel* m_platformIcon;
    QLabel* m_titleLabel;
    QLabel* m_descriptionLabel;
    QLabel* m_statusLabel;
    QPushButton* m_connectButton;
    QPushButton* m_copyUrlButton;
    QPushButton* m_backButton;

    PlatformType m_selectedPlatform;
    QString m_pendingState;
    QString m_authUrl;
    QTimer* m_pollTimer;
    QNetworkAccessManager* m_networkManager;

    static const QString PROXY_URL;
};

#endif // ADD_ACCOUNT_DIALOG_H
