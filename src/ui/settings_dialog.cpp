#include "settings_dialog.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "database/account_dao.h"
#include "core/color_utils.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QGroupBox>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>

const QString SettingsDialog::PROXY_URL = "http://localhost:8688";

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , m_tabWidget(new QTabWidget(this))
    , m_applyButton(new QPushButton("Apply", this))
    , m_cancelButton(new QPushButton("Cancel", this))
    , m_networkManager(new QNetworkAccessManager(this))
    , m_oauthPollTimer(new QTimer(this))
{
    setWindowTitle("Settings");
    setModal(true);
    setMinimumSize(500, 450);

    // Setup OAuth poll timer
    m_oauthPollTimer->setInterval(2000); // Poll every 2 seconds
    connect(m_oauthPollTimer, &QTimer::timeout, this, &SettingsDialog::onOAuthPollTimer);

    QVBoxLayout* layout = new QVBoxLayout(this);

    // Tabs
    m_tabWidget->addTab(createAppearanceTab(), "Appearance");
    m_tabWidget->addTab(createChatTab(), "Chat");
    m_tabWidget->addTab(createAccountsTab(), "Accounts");
    layout->addWidget(m_tabWidget);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_cancelButton);
    buttonLayout->addWidget(m_applyButton);
    layout->addLayout(buttonLayout);

    setLayout(layout);

    connect(m_applyButton, &QPushButton::clicked, this, &SettingsDialog::onApply);
    connect(m_cancelButton, &QPushButton::clicked, this, &SettingsDialog::onCancel);

    loadSettings();
}

QWidget* SettingsDialog::createAppearanceTab()
{
    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Theme
    QGroupBox* themeGroup = new QGroupBox("Theme", widget);
    QVBoxLayout* themeLayout = new QVBoxLayout(themeGroup);
    m_darkModeCheck = new QCheckBox("Dark Mode", themeGroup);
    themeLayout->addWidget(m_darkModeCheck);
    layout->addWidget(themeGroup);

    // Messages
    QGroupBox* msgGroup = new QGroupBox("Messages", widget);
    QFormLayout* msgLayout = new QFormLayout(msgGroup);

    m_timestampCombo = new QComboBox(msgGroup);
    m_timestampCombo->addItem("None", static_cast<int>(TimestampFormat::None));
    m_timestampCombo->addItem("12-hour (1:30 PM)", static_cast<int>(TimestampFormat::Time12h));
    m_timestampCombo->addItem("24-hour (13:30)", static_cast<int>(TimestampFormat::Time24h));
    m_timestampCombo->addItem("Relative (5m ago)", static_cast<int>(TimestampFormat::Relative));
    msgLayout->addRow("Timestamp:", m_timestampCombo);

    m_emoteSizeCombo = new QComboBox(msgGroup);
    m_emoteSizeCombo->addItem("Small (18px)", static_cast<int>(EmoteSize::Small));
    m_emoteSizeCombo->addItem("Medium (28px)", static_cast<int>(EmoteSize::Medium));
    m_emoteSizeCombo->addItem("Large (48px)", static_cast<int>(EmoteSize::Large));
    msgLayout->addRow("Emote Size:", m_emoteSizeCombo);

    m_showBadgesCheck = new QCheckBox("Show user badges", msgGroup);
    msgLayout->addRow("", m_showBadgesCheck);

    m_showDeletedCheck = new QCheckBox("Show deleted messages", msgGroup);
    msgLayout->addRow("", m_showDeletedCheck);

    m_compactModeCheck = new QCheckBox("Compact mode", msgGroup);
    msgLayout->addRow("", m_compactModeCheck);

    layout->addWidget(msgGroup);
    layout->addStretch();

    return widget;
}

QWidget* SettingsDialog::createChatTab()
{
    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Behavior
    QGroupBox* behaviorGroup = new QGroupBox("Behavior", widget);
    QFormLayout* behaviorLayout = new QFormLayout(behaviorGroup);

    m_historyLimitSpin = new QSpinBox(behaviorGroup);
    m_historyLimitSpin->setRange(100, 10000);
    m_historyLimitSpin->setSingleStep(100);
    behaviorLayout->addRow("Message History:", m_historyLimitSpin);

    m_autoScrollCheck = new QCheckBox("Auto-scroll to new messages", behaviorGroup);
    behaviorLayout->addRow("", m_autoScrollCheck);

    layout->addWidget(behaviorGroup);

    // Logging
    QGroupBox* loggingGroup = new QGroupBox("Logging", widget);
    QVBoxLayout* loggingLayout = new QVBoxLayout(loggingGroup);

    m_enableLoggingCheck = new QCheckBox("Enable chat logging", loggingGroup);
    loggingLayout->addWidget(m_enableLoggingCheck);

    QHBoxLayout* pathLayout = new QHBoxLayout();
    m_logPathEdit = new QLineEdit(loggingGroup);
    m_logPathEdit->setPlaceholderText("Log directory...");
    QPushButton* browseButton = new QPushButton("Browse...", loggingGroup);
    pathLayout->addWidget(m_logPathEdit, 1);
    pathLayout->addWidget(browseButton);
    loggingLayout->addLayout(pathLayout);

    connect(browseButton, &QPushButton::clicked, this, [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Select Log Directory");
        if (!dir.isEmpty()) {
            m_logPathEdit->setText(dir);
        }
    });

    layout->addWidget(loggingGroup);
    layout->addStretch();

    return widget;
}

QWidget* SettingsDialog::createAccountsTab()
{
    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Twitch API
    QGroupBox* twitchGroup = new QGroupBox("Twitch API", widget);
    QFormLayout* twitchLayout = new QFormLayout(twitchGroup);

    m_clientIdEdit = new QLineEdit(twitchGroup);
    m_clientIdEdit->setPlaceholderText("Your Twitch Client ID");
    twitchLayout->addRow("Client ID:", m_clientIdEdit);

    m_clientSecretEdit = new QLineEdit(twitchGroup);
    m_clientSecretEdit->setPlaceholderText("Your Twitch Client Secret");
    m_clientSecretEdit->setEchoMode(QLineEdit::Password);
    twitchLayout->addRow("Client Secret:", m_clientSecretEdit);

    QLabel* helpLabel = new QLabel(
        "<a href=\"https://dev.twitch.tv/console/apps\">Get your Twitch API credentials</a>",
        twitchGroup
    );
    helpLabel->setOpenExternalLinks(true);
    twitchLayout->addRow("", helpLabel);

    layout->addWidget(twitchGroup);

    // Video Player Settings
    QGroupBox* videoGroup = new QGroupBox("Video Player", widget);
    QFormLayout* videoLayout = new QFormLayout(videoGroup);

    m_videoTokenEdit = new QLineEdit(videoGroup);
    m_videoTokenEdit->setPlaceholderText("Optional: auth-token from browser cookies");
    m_videoTokenEdit->setEchoMode(QLineEdit::Password);
    videoLayout->addRow("Video Token:", m_videoTokenEdit);

    QLabel* videoHelpLabel = new QLabel(
        "<small>Optional OAuth token for ad-free video playback.<br>"
        "To obtain: Open Chrome DevTools → Application → Cookies → twitch.tv → copy 'auth-token' value.<br>"
        "Only works if you have Twitch Turbo or are subscribed to the channel.</small>",
        videoGroup
    );
    videoHelpLabel->setWordWrap(true);
    videoHelpLabel->setStyleSheet("color: #888888;");
    videoLayout->addRow("", videoHelpLabel);

    layout->addWidget(videoGroup);

    // Accounts Management
    QGroupBox* accountsGroup = new QGroupBox("Linked Accounts", widget);
    QVBoxLayout* accountsLayout = new QVBoxLayout(accountsGroup);

    m_accountList = new QListWidget(accountsGroup);
    m_accountList->setSelectionMode(QAbstractItemView::SingleSelection);
    accountsLayout->addWidget(m_accountList);

    // Account buttons
    QHBoxLayout* accountButtonsLayout = new QHBoxLayout();
    m_addAccountButton = new QPushButton("Add Account...", accountsGroup);
    m_removeAccountButton = new QPushButton("Remove", accountsGroup);
    m_removeAccountButton->setEnabled(false);

    accountButtonsLayout->addWidget(m_addAccountButton);
    accountButtonsLayout->addWidget(m_removeAccountButton);
    accountButtonsLayout->addStretch();
    accountsLayout->addLayout(accountButtonsLayout);

    // Color picker
    QHBoxLayout* colorLayout = new QHBoxLayout();
    QLabel* colorLabel = new QLabel("Account Color:", accountsGroup);
    m_colorButton = new QPushButton(accountsGroup);
    m_colorButton->setFixedSize(60, 24);
    m_colorButton->setEnabled(false);
    updateAccountColorButton(QColor());

    colorLayout->addWidget(colorLabel);
    colorLayout->addWidget(m_colorButton);
    colorLayout->addStretch();
    accountsLayout->addLayout(colorLayout);

    layout->addWidget(accountsGroup);

    // Connect signals
    connect(m_accountList, &QListWidget::itemSelectionChanged,
            this, &SettingsDialog::onAccountSelected);
    connect(m_addAccountButton, &QPushButton::clicked,
            this, &SettingsDialog::onAddAccount);
    connect(m_removeAccountButton, &QPushButton::clicked,
            this, &SettingsDialog::onRemoveAccount);
    connect(m_colorButton, &QPushButton::clicked,
            this, &SettingsDialog::onChangeAccountColor);

    // Populate account list
    refreshAccountList();

    return widget;
}

void SettingsDialog::refreshAccountList()
{
    m_accountList->clear();
    m_selectedAccountId = 0;

    QList<AccountRecord> accounts = AccountManager::instance()->getAllAccounts();

    for (const AccountRecord& account : accounts) {
        QString displayText = account.displayName.isEmpty() ? account.username : account.displayName;
        QString platformText = platformTypeToString(account.platform);
        QString itemText = QString("%1 (%2)").arg(displayText, platformText);

        QListWidgetItem* item = new QListWidgetItem(itemText);
        item->setData(Qt::UserRole, account.id);
        item->setData(Qt::UserRole + 1, account.color.rgba());

        // Show color indicator
        if (account.color.isValid()) {
            QPixmap pixmap(16, 16);
            pixmap.fill(account.color);
            item->setIcon(QIcon(pixmap));
        }

        m_accountList->addItem(item);
    }

    m_removeAccountButton->setEnabled(false);
    m_colorButton->setEnabled(false);
}

void SettingsDialog::onAccountSelected()
{
    QListWidgetItem* item = m_accountList->currentItem();
    bool hasSelection = (item != nullptr);

    m_removeAccountButton->setEnabled(hasSelection);
    m_colorButton->setEnabled(hasSelection);

    if (hasSelection) {
        m_selectedAccountId = item->data(Qt::UserRole).toInt();
        QColor color = QColor::fromRgba(item->data(Qt::UserRole + 1).toUInt());
        m_selectedAccountColor = color;
        updateAccountColorButton(color);
    } else {
        m_selectedAccountId = 0;
        m_selectedAccountColor = QColor();
        updateAccountColorButton(QColor());
    }
}

void SettingsDialog::updateAccountColorButton(const QColor& color)
{
    if (color.isValid()) {
        m_colorButton->setStyleSheet(
            QString("QPushButton { background-color: %1; border: 1px solid #53535f; border-radius: 4px; }")
                .arg(color.name())
        );
        m_colorButton->setText("");
    } else {
        m_colorButton->setStyleSheet(
            "QPushButton { background-color: #2f2f33; border: 1px solid #53535f; border-radius: 4px; color: #888; }"
        );
        m_colorButton->setText("...");
    }
}

void SettingsDialog::onAddAccount()
{
    if (m_oauthPollTimer->isActive()) {
        QMessageBox::information(this, "Add Account",
            "An authentication is already in progress.\n\n"
            "Please complete or cancel the current authentication first.");
        return;
    }

    // Request auth URL from proxy
    QNetworkRequest request(QUrl(PROXY_URL + "/twitch/auth/url"));
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            QMessageBox::warning(this, "Connection Error",
                QString("Failed to connect to API proxy.\n\n"
                        "Make sure the API proxy server is running:\n"
                        "cd api_proxy && node server.js\n\n"
                        "Error: %1").arg(reply->errorString()));
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject data = doc.object();
        onOAuthUrlReceived(data);
    });
}

void SettingsDialog::onOAuthUrlReceived(const QJsonObject& data)
{
    QString authUrl = data["url"].toString();
    m_pendingOAuthState = data["state"].toString();

    if (authUrl.isEmpty() || m_pendingOAuthState.isEmpty()) {
        QMessageBox::warning(this, "Error",
            "Failed to get authorization URL from proxy.");
        return;
    }

    // Start polling for OAuth completion
    m_oauthPollTimer->start();
    m_addAccountButton->setEnabled(false);
    m_addAccountButton->setText("Waiting for auth...");

    // Open browser
    QDesktopServices::openUrl(QUrl(authUrl));
}

void SettingsDialog::onOAuthPollTimer()
{
    if (m_pendingOAuthState.isEmpty()) {
        m_oauthPollTimer->stop();
        return;
    }

    QNetworkRequest request(QUrl(PROXY_URL + "/twitch/auth/status/" + m_pendingOAuthState));
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            // Connection error - keep polling
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject data = doc.object();
        onOAuthStatusReceived(data);
    });
}

void SettingsDialog::onOAuthStatusReceived(const QJsonObject& data)
{
    QString status = data["status"].toString();

    if (status == "pending") {
        // Still waiting, continue polling
        return;
    }

    // Stop polling
    m_oauthPollTimer->stop();
    m_pendingOAuthState.clear();
    m_addAccountButton->setEnabled(true);
    m_addAccountButton->setText("Add Account...");

    if (status == "complete") {
        QJsonObject authData = data["data"].toObject();

        // Get existing colors for distinctive color generation
        QList<QColor> existingColors;
        QList<AccountRecord> accounts = AccountManager::instance()->getAllAccounts();
        for (const AccountRecord& acc : accounts) {
            if (acc.color.isValid()) {
                existingColors.append(acc.color);
            }
        }

        // Create new account
        AccountRecord newAccount;
        newAccount.platform = PlatformType::Twitch;
        newAccount.userId = authData["user_id"].toString();
        newAccount.username = authData["login"].toString();
        newAccount.displayName = authData["display_name"].toString();
        newAccount.accessToken = authData["access_token"].toString();
        newAccount.refreshToken = authData["refresh_token"].toString();

        int expiresIn = authData["expires_in"].toInt();
        newAccount.expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

        // Generate distinctive color
        newAccount.color = ColorUtils::generateDistinctiveColor(existingColors);

        // Save account
        if (AccountManager::instance()->saveAccount(newAccount)) {
            QMessageBox::information(this, "Success",
                QString("Successfully added account: %1").arg(newAccount.displayName));
            refreshAccountList();
        } else {
            QMessageBox::warning(this, "Error",
                "Failed to save account to database.");
        }
    } else {
        QMessageBox::warning(this, "Authentication Failed",
            "The authentication process was cancelled or failed.");
    }
}

void SettingsDialog::onRemoveAccount()
{
    if (m_selectedAccountId <= 0) return;

    QListWidgetItem* item = m_accountList->currentItem();
    if (!item) return;

    QString accountName = item->text();

    // Check if any channels are using this account
    QList<int> affectedTabs = ChatTabManager::instance()->getTabsUsingAccount(m_selectedAccountId);

    if (affectedTabs.isEmpty()) {
        // No channels using this account - simple removal
        QMessageBox::StandardButton reply = QMessageBox::question(this, "Remove Account",
            QString("Are you sure you want to remove the account '%1'?").arg(accountName),
            QMessageBox::Yes | QMessageBox::No);

        if (reply == QMessageBox::Yes) {
            AccountManager::instance()->deleteAccount(m_selectedAccountId);
            refreshAccountList();
            emit accountRemoved();
        }
    } else {
        // Channels are using this account - ask what to do
        QMessageBox msgBox(this);
        msgBox.setWindowTitle("Remove Account");
        msgBox.setText(QString("The account '%1' is used by %2 channel(s).\n\n"
                               "What would you like to do with these channels?")
                       .arg(accountName)
                       .arg(affectedTabs.size()));

        QPushButton* removeChannelsBtn = msgBox.addButton("Remove Channels", QMessageBox::DestructiveRole);
        QPushButton* switchToAnonBtn = msgBox.addButton("Switch to Anonymous", QMessageBox::AcceptRole);
        QPushButton* cancelBtn = msgBox.addButton(QMessageBox::Cancel);

        msgBox.setDefaultButton(cancelBtn);
        msgBox.exec();

        if (msgBox.clickedButton() == cancelBtn) {
            return;
        }

        if (msgBox.clickedButton() == removeChannelsBtn) {
            // Remove all channels using this account (iterate in reverse to maintain indices)
            for (int i = affectedTabs.size() - 1; i >= 0; --i) {
                ChatTabManager::instance()->closeTab(affectedTabs[i]);
            }
        } else if (msgBox.clickedButton() == switchToAnonBtn) {
            // Switch all affected channels to anonymous
            for (int tabIndex : affectedTabs) {
                ChatTabManager::instance()->setTabToAnonymous(tabIndex);
            }
        }

        // Now delete the account
        AccountManager::instance()->deleteAccount(m_selectedAccountId);
        refreshAccountList();
        emit accountRemoved();
    }
}

void SettingsDialog::onChangeAccountColor()
{
    if (m_selectedAccountId <= 0) return;

    QColor initialColor = m_selectedAccountColor.isValid() ? m_selectedAccountColor : Qt::white;
    QColor newColor = QColorDialog::getColor(initialColor, this, "Select Account Color",
                                              QColorDialog::ShowAlphaChannel);

    if (newColor.isValid()) {
        m_selectedAccountColor = newColor;
        updateAccountColorButton(newColor);

        // Update in database
        AccountDao accountDao;
        AccountRecord account = accountDao.getAccountById(m_selectedAccountId);
        if (account.id > 0) {
            int accountId = m_selectedAccountId;  // Save before refreshAccountList clears it
            account.color = newColor;
            accountDao.updateAccount(account);

            // Notify that account color changed (before refreshAccountList which resets m_selectedAccountId)
            emit accountColorChanged(accountId, newColor);

            refreshAccountList();

            // Re-select the item
            for (int i = 0; i < m_accountList->count(); ++i) {
                if (m_accountList->item(i)->data(Qt::UserRole).toInt() == accountId) {
                    m_accountList->setCurrentRow(i);
                    break;
                }
            }
        }
    }
}

void SettingsDialog::loadSettings()
{
    SettingsManager* settings = SettingsManager::instance();

    // Appearance
    m_darkModeCheck->setChecked(settings->isDarkMode());
    m_timestampCombo->setCurrentIndex(
        m_timestampCombo->findData(static_cast<int>(settings->timestampFormat())));
    m_emoteSizeCombo->setCurrentIndex(
        m_emoteSizeCombo->findData(static_cast<int>(settings->emoteSize())));
    m_showBadgesCheck->setChecked(settings->showBadges());
    m_showDeletedCheck->setChecked(settings->showDeletedMessages());
    m_compactModeCheck->setChecked(settings->compactMode());

    // Chat
    m_historyLimitSpin->setValue(settings->messageHistoryLimit());
    m_autoScrollCheck->setChecked(settings->scrollOnNewMessage());
    m_enableLoggingCheck->setChecked(settings->enableChatLogging());
    m_logPathEdit->setText(settings->chatLogPath());

    // Accounts
    m_clientIdEdit->setText(settings->twitchClientId());
    m_clientSecretEdit->setText(settings->twitchClientSecret());
    m_videoTokenEdit->setText(settings->twitchVideoToken());
}

void SettingsDialog::saveSettings()
{
    SettingsManager* settings = SettingsManager::instance();

    // Appearance
    settings->setDarkMode(m_darkModeCheck->isChecked());
    settings->setTimestampFormat(
        static_cast<TimestampFormat>(m_timestampCombo->currentData().toInt()));
    settings->setEmoteSize(
        static_cast<EmoteSize>(m_emoteSizeCombo->currentData().toInt()));
    settings->setShowBadges(m_showBadgesCheck->isChecked());
    settings->setShowDeletedMessages(m_showDeletedCheck->isChecked());
    settings->setCompactMode(m_compactModeCheck->isChecked());

    // Chat
    settings->setMessageHistoryLimit(m_historyLimitSpin->value());
    settings->setScrollOnNewMessage(m_autoScrollCheck->isChecked());
    settings->setEnableChatLogging(m_enableLoggingCheck->isChecked());
    settings->setChatLogPath(m_logPathEdit->text());

    // Accounts
    settings->setTwitchClientId(m_clientIdEdit->text());
    settings->setTwitchClientSecret(m_clientSecretEdit->text());
    settings->setTwitchVideoToken(m_videoTokenEdit->text());
}

void SettingsDialog::onApply()
{
    saveSettings();
    accept();
}

void SettingsDialog::onCancel()
{
    reject();
}
