#include "settings_dialog.h"
#include "account_status.h"
#include "add_account_dialog.h"
#include "kick_session_dialog.h"
#include "form_labels.h"
#include "language_settings_page.h"
#include "emotes/emote_cache.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "database/account_dao.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QGroupBox>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QScrollArea>

static constexpr int NAME_ROLE = Qt::UserRole + 2;  // Without the status that the row also shows

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , m_tabWidget(new QTabWidget(this))
    , m_languagePage(new LanguageSettingsPage())
    , m_applyButton(new QPushButton("Apply", this))
    , m_cancelButton(new QPushButton("Cancel", this))
{
    setWindowTitle("Settings");
    setModal(true);
    setMinimumSize(500, 450);

    QVBoxLayout* layout = new QVBoxLayout(this);

    // Tabs
    m_tabWidget->addTab(createAppearanceTab(), "Appearance");
    m_tabWidget->addTab(createChatTab(), "Chat");
    m_tabWidget->addTab(m_languagePage, "Captions && Translation");
    m_tabWidget->addTab(createAccountsTab(), "Accounts");
    layout->addWidget(m_tabWidget);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_cancelButton);
    buttonLayout->addWidget(m_applyButton);
    layout->addLayout(buttonLayout);

    setLayout(layout);
    alignFormLabels(this);

    connect(m_applyButton, &QPushButton::clicked, this, &SettingsDialog::onApply);
    connect(m_cancelButton, &QPushButton::clicked, this, &SettingsDialog::onCancel);

    loadSettings();
}

QWidget* SettingsDialog::createAppearanceTab()
{
    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Messages
    QGroupBox* msgGroup = new QGroupBox("Messages", widget);
    QFormLayout* msgLayout = new QFormLayout(msgGroup);

    m_fontSizeCombo = new QComboBox(msgGroup);
    m_fontSizeCombo->setObjectName("chatFontSize");
    m_fontSizeCombo->addItem("Small (10pt)", 10);
    m_fontSizeCombo->addItem("Medium (12pt)", 12);
    m_fontSizeCombo->addItem("Large (14pt)", 14);
    m_fontSizeCombo->addItem("Extra Large (16pt)", 16);
    msgLayout->addRow("Font Size:", m_fontSizeCombo);

    m_emoteSizeCombo = new QComboBox(msgGroup);
    m_emoteSizeCombo->addItem("Small (18px)", static_cast<int>(EmoteSize::Small));
    m_emoteSizeCombo->addItem("Medium (28px)", static_cast<int>(EmoteSize::Medium));
    m_emoteSizeCombo->addItem("Large (48px)", static_cast<int>(EmoteSize::Large));
    msgLayout->addRow("Emote Size:", m_emoteSizeCombo);

    m_timestampCombo = new QComboBox(msgGroup);
    m_timestampCombo->addItem("None", static_cast<int>(TimestampFormat::None));
    m_timestampCombo->addItem("12-hour (1:30 PM)", static_cast<int>(TimestampFormat::Time12h));
    m_timestampCombo->addItem("24-hour (13:30)", static_cast<int>(TimestampFormat::Time24h));
    m_timestampCombo->addItem("Relative (5m ago)", static_cast<int>(TimestampFormat::Relative));
    msgLayout->addRow("Timestamp:", m_timestampCombo);

    m_showBadgesCheck = new QCheckBox("Show user badges", msgGroup);
    msgLayout->addRow("", m_showBadgesCheck);

    m_showDeletedCheck = new QCheckBox("Show deleted messages", msgGroup);
    msgLayout->addRow("", m_showDeletedCheck);

    layout->addWidget(msgGroup);

    // Header above each chat
    QGroupBox* headerGroup = new QGroupBox("Chat Header", widget);
    QFormLayout* headerLayout = new QFormLayout(headerGroup);

    m_paneAccountCombo = new QComboBox(headerGroup);
    m_paneAccountCombo->setObjectName("paneAccountIcon");
    m_paneAccountCombo->addItem("Only in combined tabs", static_cast<int>(PaneAccountIcon::CombinedTabs));
    m_paneAccountCombo->addItem("Always", static_cast<int>(PaneAccountIcon::Always));
    m_paneAccountCombo->addItem("Never", static_cast<int>(PaneAccountIcon::Never));
    headerLayout->addRow("Account Picture:", m_paneAccountCombo);

    m_paneLiveDotCheck = new QCheckBox("Show live dot", headerGroup);
    m_paneLiveDotCheck->setObjectName("showPaneLiveDot");
    headerLayout->addRow("", m_paneLiveDotCheck);

    m_paneViewersCheck = new QCheckBox("Show viewer count", headerGroup);
    m_paneViewersCheck->setObjectName("showPaneViewers");
    headerLayout->addRow("", m_paneViewersCheck);

    layout->addWidget(headerGroup);
    layout->addStretch();

    return widget;
}

QWidget* SettingsDialog::createChatTab()
{
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Tab behavior
    QGroupBox* tabGroup = new QGroupBox("Tab Close Button", widget);
    QVBoxLayout* tabLayout = new QVBoxLayout(tabGroup);

    m_closeHidesRadio = new QRadioButton("Hide tab (keep connection alive)", tabGroup);
    m_closeDisconnectsRadio = new QRadioButton("Close tab (disconnect)", tabGroup);
    tabLayout->addWidget(m_closeHidesRadio);
    tabLayout->addWidget(m_closeDisconnectsRadio);

    layout->addWidget(tabGroup);

    // Behavior
    QGroupBox* behaviorGroup = new QGroupBox("Behavior", widget);
    QFormLayout* behaviorLayout = new QFormLayout(behaviorGroup);

    m_historyLimitSpin = new QSpinBox(behaviorGroup);
    m_historyLimitSpin->setObjectName("messageHistoryLimit");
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

    // Raw logging
    m_enableRawLoggingCheck = new QCheckBox("Enable raw logging (IRC/JSON)", loggingGroup);
    loggingLayout->addWidget(m_enableRawLoggingCheck);

    QHBoxLayout* rawPathLayout = new QHBoxLayout();
    m_rawLogPathEdit = new QLineEdit(loggingGroup);
    m_rawLogPathEdit->setPlaceholderText("Raw log directory...");
    QPushButton* rawBrowseButton = new QPushButton("Browse...", loggingGroup);
    rawPathLayout->addWidget(m_rawLogPathEdit, 1);
    rawPathLayout->addWidget(rawBrowseButton);
    loggingLayout->addLayout(rawPathLayout);

    connect(rawBrowseButton, &QPushButton::clicked, this, [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Select Raw Log Directory");
        if (!dir.isEmpty()) {
            m_rawLogPathEdit->setText(dir);
        }
    });

    layout->addWidget(loggingGroup);

    // Connection rate limiting
    QGroupBox* connectionGroup = new QGroupBox("Connection", widget);
    QFormLayout* connectionLayout = new QFormLayout(connectionGroup);

    m_kickDelaySpinBox = new QSpinBox(connectionGroup);
    m_kickDelaySpinBox->setRange(0, 5000);
    m_kickDelaySpinBox->setSingleStep(100);
    m_kickDelaySpinBox->setSuffix(" ms");
    connectionLayout->addRow("Kick delay:", m_kickDelaySpinBox);

    m_twitchDelaySpinBox = new QSpinBox(connectionGroup);
    m_twitchDelaySpinBox->setRange(0, 5000);
    m_twitchDelaySpinBox->setSingleStep(100);
    m_twitchDelaySpinBox->setSuffix(" ms");
    connectionLayout->addRow("Twitch delay:", m_twitchDelaySpinBox);

    m_maxConcurrentSpinBox = new QSpinBox(connectionGroup);
    m_maxConcurrentSpinBox->setRange(1, 10);
    connectionLayout->addRow("Max concurrent:", m_maxConcurrentSpinBox);

    layout->addWidget(connectionGroup);
    layout->addStretch();

    scrollArea->setWidget(widget);
    return scrollArea;
}

QWidget* SettingsDialog::createAccountsTab()
{
    QWidget* widget = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(widget);

    // Accounts Management
    QGroupBox* accountsGroup = new QGroupBox("Linked Accounts", widget);
    QVBoxLayout* accountsLayout = new QVBoxLayout(accountsGroup);

    m_accountList = new QListWidget(accountsGroup);
    m_accountList->setObjectName("linkedAccounts");
    m_accountList->setSelectionMode(QAbstractItemView::SingleSelection);
    accountsLayout->addWidget(m_accountList);

    // Account buttons
    QHBoxLayout* accountButtonsLayout = new QHBoxLayout();
    m_addAccountButton = new QPushButton("Add Account...", accountsGroup);
    m_reauthenticateButton = new QPushButton("Reauthenticate...", accountsGroup);
    m_reauthenticateButton->setEnabled(false);
    m_kickSessionButton = new QPushButton("Kick Emotes...", accountsGroup);
    m_kickSessionButton->setEnabled(false);
    m_kickSessionButton->setToolTip("Load the emotes of channels a Kick account is subscribed to");
    m_removeAccountButton = new QPushButton("Remove", accountsGroup);
    m_removeAccountButton->setEnabled(false);

    accountButtonsLayout->addWidget(m_addAccountButton);
    accountButtonsLayout->addWidget(m_reauthenticateButton);
    accountButtonsLayout->addWidget(m_kickSessionButton);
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

    // Video Player Settings
    QGroupBox* videoGroup = new QGroupBox("Video Player", widget);
    QFormLayout* videoLayout = new QFormLayout(videoGroup);

    m_videoBufferSpin = new QSpinBox(videoGroup);
    m_videoBufferSpin->setObjectName("videoBuffer");
    m_videoBufferSpin->setRange(1, 20);
    m_videoBufferSpin->setSuffix(" seconds");
    m_videoBufferSpin->setToolTip("More prevents interruptions on slow connections, and gives captions and "
                                  "translations more time.\nLess is closer to live.");
    videoLayout->addRow("Buffer:", m_videoBufferSpin);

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
    layout->addStretch();

    // Connect signals
    connect(m_accountList, &QListWidget::itemSelectionChanged,
            this, &SettingsDialog::onAccountSelected);
    connect(m_addAccountButton, &QPushButton::clicked,
            this, &SettingsDialog::onAddAccount);
    connect(m_reauthenticateButton, &QPushButton::clicked,
            this, &SettingsDialog::onReauthenticateAccount);
    connect(m_kickSessionButton, &QPushButton::clicked,
            this, &SettingsDialog::onKickSession);
    connect(m_removeAccountButton, &QPushButton::clicked,
            this, &SettingsDialog::onRemoveAccount);
    connect(m_colorButton, &QPushButton::clicked,
            this, &SettingsDialog::onChangeAccountColor);

    connect(EmoteCache::instance(), &EmoteCache::accountEmotesChanged, this, &SettingsDialog::updateAccountStatus);
    connect(AccountManager::instance(), &AccountManager::authStateChanged, this, &SettingsDialog::updateAccountStatus);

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
        const QString displayText = account.displayName.isEmpty() ? account.username : account.displayName;
        auto* item = new QListWidgetItem();
        item->setData(NAME_ROLE, QString("%1 (%2)").arg(displayText, platformTypeToString(account.platform)));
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
    updateAccountStatus();

    // Only as tall as its rows; longer lists scroll
    const int rows = qBound(1, m_accountList->count(), 8);
    const int rowHeight = qMax(m_accountList->sizeHintForRow(0), m_accountList->fontMetrics().height() + 8);
    m_accountList->setFixedHeight(rows * rowHeight + 2 * m_accountList->frameWidth() + 8);

    m_reauthenticateButton->setEnabled(false);
    m_kickSessionButton->setEnabled(false);
    m_removeAccountButton->setEnabled(false);
    m_colorButton->setEnabled(false);
}

void SettingsDialog::updateAccountStatus()
{
    for (int i = 0; i < m_accountList->count(); ++i) {
        auto* item = m_accountList->item(i);
        const int id = item->data(Qt::UserRole).toInt();
        QStringList parts{item->data(NAME_ROLE).toString()};
        if (AccountManager::instance()->isLoginExpired(id)) parts << "Login expired";
        parts << accountEmotesText(id);
        item->setText(parts.join("  ·  "));
        item->setToolTip(item->text());
    }
}

void SettingsDialog::onAccountSelected()
{
    QListWidgetItem* item = m_accountList->currentItem();
    bool hasSelection = (item != nullptr);

    m_reauthenticateButton->setEnabled(hasSelection);
    m_kickSessionButton->setEnabled(hasSelection &&
        AccountDao().getAccountById(item->data(Qt::UserRole).toInt()).platform == PlatformType::Kick);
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
    AddAccountDialog dialog(this);
    connect(&dialog, &AddAccountDialog::accountAdded, this, &SettingsDialog::refreshAccountList);
    dialog.exec();
}

void SettingsDialog::onKickSession()
{
    KickSessionDialog(m_selectedAccountId, this).exec();
}

void SettingsDialog::onReauthenticateAccount()
{
    const AccountRecord account = AccountDao().getAccountById(m_selectedAccountId);
    if (account.id <= 0) return;
    AddAccountDialog dialog(account, this);
    connect(&dialog, &AddAccountDialog::accountAdded, this, &SettingsDialog::refreshAccountList);
    dialog.exec();
}

void SettingsDialog::onRemoveAccount()
{
    if (m_selectedAccountId <= 0) return;

    QListWidgetItem* item = m_accountList->currentItem();
    if (!item) return;

    const QString accountName = item->data(NAME_ROLE).toString();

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
                ChatTabManager::instance()->setAccountToAnonymous(tabIndex, m_selectedAccountId);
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
            AccountManager::instance()->saveAccount(account);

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
    m_fontSizeCombo->setCurrentIndex(
        m_fontSizeCombo->findData(settings->chatFontSize()));
    m_timestampCombo->setCurrentIndex(
        m_timestampCombo->findData(static_cast<int>(settings->timestampFormat())));
    m_emoteSizeCombo->setCurrentIndex(
        m_emoteSizeCombo->findData(static_cast<int>(settings->emoteSize())));
    m_showBadgesCheck->setChecked(settings->showBadges());
    m_showDeletedCheck->setChecked(settings->showDeletedMessages());
    m_paneAccountCombo->setCurrentIndex(
        m_paneAccountCombo->findData(static_cast<int>(settings->paneAccountIcon())));
    m_paneLiveDotCheck->setChecked(settings->showPaneLiveDot());
    m_paneViewersCheck->setChecked(settings->showPaneViewers());

    // Chat
    if (settings->tabCloseHides()) {
        m_closeHidesRadio->setChecked(true);
    } else {
        m_closeDisconnectsRadio->setChecked(true);
    }
    m_historyLimitSpin->setValue(settings->messageHistoryLimit());
    m_autoScrollCheck->setChecked(settings->scrollOnNewMessage());
    m_enableLoggingCheck->setChecked(settings->enableChatLogging());
    m_logPathEdit->setText(settings->chatLogPath());
    m_enableRawLoggingCheck->setChecked(settings->enableRawLogging());
    m_rawLogPathEdit->setText(settings->rawLogPath());

    // Connection
    m_kickDelaySpinBox->setValue(settings->kickConnectionDelayMs());
    m_twitchDelaySpinBox->setValue(settings->twitchConnectionDelayMs());
    m_maxConcurrentSpinBox->setValue(settings->maxConcurrentConnections());

    m_languagePage->load();

    // Accounts
    m_videoBufferSpin->setValue(settings->videoBuffer());
    m_videoTokenEdit->setText(settings->twitchVideoToken());
}

void SettingsDialog::saveSettings()
{
    SettingsManager* settings = SettingsManager::instance();

    // Appearance
    settings->setChatFontSize(m_fontSizeCombo->currentData().toInt());
    settings->setTimestampFormat(
        static_cast<TimestampFormat>(m_timestampCombo->currentData().toInt()));
    settings->setEmoteSize(
        static_cast<EmoteSize>(m_emoteSizeCombo->currentData().toInt()));
    settings->setShowBadges(m_showBadgesCheck->isChecked());
    settings->setShowDeletedMessages(m_showDeletedCheck->isChecked());
    settings->setPaneAccountIcon(
        static_cast<PaneAccountIcon>(m_paneAccountCombo->currentData().toInt()));
    settings->setShowPaneLiveDot(m_paneLiveDotCheck->isChecked());
    settings->setShowPaneViewers(m_paneViewersCheck->isChecked());

    // Chat
    settings->setTabCloseHides(m_closeHidesRadio->isChecked());
    settings->setMessageHistoryLimit(m_historyLimitSpin->value());
    settings->setScrollOnNewMessage(m_autoScrollCheck->isChecked());
    settings->setEnableChatLogging(m_enableLoggingCheck->isChecked());
    settings->setChatLogPath(m_logPathEdit->text());
    settings->setEnableRawLogging(m_enableRawLoggingCheck->isChecked());
    settings->setRawLogPath(m_rawLogPathEdit->text());

    // Connection
    settings->setKickConnectionDelayMs(m_kickDelaySpinBox->value());
    settings->setTwitchConnectionDelayMs(m_twitchDelaySpinBox->value());
    settings->setMaxConcurrentConnections(m_maxConcurrentSpinBox->value());

    m_languagePage->save();

    // Accounts
    settings->setVideoBuffer(m_videoBufferSpin->value());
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
