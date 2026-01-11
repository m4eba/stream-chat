#ifndef SETTINGS_DIALOG_H
#define SETTINGS_DIALOG_H

#include <QDialog>
#include <QTabWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QColor>
#include <QNetworkAccessManager>
#include <QTimer>

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

signals:
    void accountRemoved();
    void accountColorChanged(int accountId, const QColor& color);

private slots:
    void onApply();
    void onCancel();
    void loadSettings();
    void saveSettings();

    // Account management slots
    void onAddAccount();
    void onRemoveAccount();
    void onAccountSelected();
    void onChangeAccountColor();
    void onOAuthPollTimer();
    void onOAuthUrlReceived(const QJsonObject& data);
    void onOAuthStatusReceived(const QJsonObject& data);

private:
    QWidget* createAppearanceTab();
    QWidget* createChatTab();
    QWidget* createAccountsTab();
    void refreshAccountList();
    void updateAccountColorButton(const QColor& color);

    QTabWidget* m_tabWidget;
    QPushButton* m_applyButton;
    QPushButton* m_cancelButton;

    // Appearance settings
    QCheckBox* m_darkModeCheck;
    QComboBox* m_timestampCombo;
    QComboBox* m_emoteSizeCombo;
    QCheckBox* m_showBadgesCheck;
    QCheckBox* m_showDeletedCheck;
    QCheckBox* m_compactModeCheck;

    // Chat settings
    QSpinBox* m_historyLimitSpin;
    QCheckBox* m_autoScrollCheck;
    QCheckBox* m_enableLoggingCheck;
    QLineEdit* m_logPathEdit;

    // Account settings
    QLineEdit* m_clientIdEdit;
    QLineEdit* m_clientSecretEdit;
    QLineEdit* m_videoTokenEdit;
    QListWidget* m_accountList;
    QPushButton* m_addAccountButton;
    QPushButton* m_removeAccountButton;
    QPushButton* m_colorButton;
    QColor m_selectedAccountColor;
    int m_selectedAccountId = 0;

    // OAuth polling
    QNetworkAccessManager* m_networkManager;
    QTimer* m_oauthPollTimer;
    QString m_pendingOAuthState;
    static const QString PROXY_URL;
};

#endif // SETTINGS_DIALOG_H
