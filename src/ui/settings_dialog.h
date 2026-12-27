#ifndef SETTINGS_DIALOG_H
#define SETTINGS_DIALOG_H

#include <QDialog>
#include <QTabWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QRadioButton>
#include <QSpinBox>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QColor>

class LanguageSettingsPage;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

signals:
    void accountRemoved();

private slots:
    void onApply();
    void onCancel();
    void loadSettings();
    void saveSettings();

    // Account management slots
    void onAddAccount();
    void onReauthenticateAccount();
    void onKickSession();
    void onRemoveAccount();
    void onAccountSelected();
    void updateAccountStatus();
    void onChangeAccountColor();

private:
    QWidget* createAppearanceTab();
    QWidget* createChatTab();
    QWidget* createAccountsTab();
    void refreshAccountList();
    void updateAccountColorButton(const QColor& color);

    QTabWidget* m_tabWidget;
    LanguageSettingsPage* m_languagePage;
    QPushButton* m_applyButton;
    QPushButton* m_cancelButton;

    // Appearance settings
    QComboBox* m_timestampCombo;
    QComboBox* m_emoteSizeCombo;
    QComboBox* m_fontSizeCombo;
    QCheckBox* m_showBadgesCheck;
    QCheckBox* m_showDeletedCheck;
    QComboBox* m_paneAccountCombo;
    QCheckBox* m_paneLiveDotCheck;
    QCheckBox* m_paneViewersCheck;

    // Chat settings
    QRadioButton* m_closeHidesRadio;
    QRadioButton* m_closeDisconnectsRadio;
    QSpinBox* m_historyLimitSpin;
    QCheckBox* m_autoScrollCheck;
    QCheckBox* m_enableLoggingCheck;
    QLineEdit* m_logPathEdit;
    QCheckBox* m_enableRawLoggingCheck;
    QLineEdit* m_rawLogPathEdit;

    // Connection settings
    QSpinBox* m_kickDelaySpinBox;
    QSpinBox* m_twitchDelaySpinBox;
    QSpinBox* m_maxConcurrentSpinBox;

    // Account settings
    QSpinBox* m_videoBufferSpin;
    QLineEdit* m_videoTokenEdit;
    QListWidget* m_accountList;
    QPushButton* m_addAccountButton;
    QPushButton* m_reauthenticateButton;
    QPushButton* m_kickSessionButton;
    QPushButton* m_removeAccountButton;
    QPushButton* m_colorButton;
    QColor m_selectedAccountColor;
    int m_selectedAccountId = 0;
};

#endif // SETTINGS_DIALOG_H
