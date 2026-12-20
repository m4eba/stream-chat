#include "join_channel_dialog.h"
#include "form_labels.h"
#include "services/account_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFormLayout>

JoinChannelDialog::JoinChannelDialog(QWidget* parent)
    : QDialog(parent)
    , m_platformCombo(new QComboBox(this))
    , m_accountCombo(new QComboBox(this))
    , m_channelInput(new QLineEdit(this))
    , m_joinButton(new QPushButton("Join", this))
    , m_cancelButton(new QPushButton("Cancel", this))
{
    setWindowTitle("Join Channel");
    setModal(true);
    setMinimumWidth(350);

    QVBoxLayout* layout = new QVBoxLayout(this);

    // Form
    QFormLayout* formLayout = new QFormLayout();

    // Platform selector
    m_platformCombo->addItem("Twitch", static_cast<int>(PlatformType::Twitch));
    m_platformCombo->addItem("Kick", static_cast<int>(PlatformType::Kick));
    formLayout->addRow("Platform:", m_platformCombo);

    // Account selector
    formLayout->addRow("Account:", m_accountCombo);
    populateAccountCombo();

    // Channel name input
    m_channelInput->setPlaceholderText("Enter channel name...");
    formLayout->addRow("Channel:", m_channelInput);

    layout->addLayout(formLayout);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_cancelButton);
    buttonLayout->addWidget(m_joinButton);
    layout->addLayout(buttonLayout);

    setLayout(layout);
    alignFormLabels(this);

    // Connections
    connect(m_joinButton, &QPushButton::clicked, this, &JoinChannelDialog::onJoinClicked);
    connect(m_cancelButton, &QPushButton::clicked, this, &JoinChannelDialog::onCancelClicked);
    connect(m_channelInput, &QLineEdit::textChanged, this, &JoinChannelDialog::validateInput);
    connect(m_channelInput, &QLineEdit::returnPressed, this, &JoinChannelDialog::onJoinClicked);
    connect(m_platformCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &JoinChannelDialog::onPlatformChanged);

    m_joinButton->setEnabled(false);
}

PlatformType JoinChannelDialog::selectedPlatform() const
{
    return static_cast<PlatformType>(m_platformCombo->currentData().toInt());
}

QString JoinChannelDialog::channelName() const
{
    return m_channelInput->text().trimmed().toLower();
}

int JoinChannelDialog::selectedAccountId() const
{
    return m_accountCombo->currentData().toInt();
}

void JoinChannelDialog::onJoinClicked()
{
    if (!channelName().isEmpty()) {
        accept();
    }
}

void JoinChannelDialog::onCancelClicked()
{
    reject();
}

void JoinChannelDialog::validateInput()
{
    m_joinButton->setEnabled(!m_channelInput->text().trimmed().isEmpty());
}

void JoinChannelDialog::onPlatformChanged(int index)
{
    Q_UNUSED(index)
    populateAccountCombo();
}

void JoinChannelDialog::populateAccountCombo()
{
    m_accountCombo->clear();

    // Add anonymous option first
    m_accountCombo->addItem("Anonymous (Read-only)", 0);

    // Get accounts for selected platform
    PlatformType platform = selectedPlatform();
    QList<AccountRecord> accounts = AccountManager::instance()->getAccountsForPlatform(platform);

    for (const AccountRecord& account : accounts) {
        QString displayText = account.displayName.isEmpty() ? account.username : account.displayName;

        // Create colored square icon
        QPixmap pixmap(12, 12);
        if (account.color.isValid()) {
            pixmap.fill(account.color);
        } else {
            pixmap.fill(Qt::transparent);
        }

        m_accountCombo->addItem(QIcon(pixmap), displayText, account.id);
    }

    // Select active account if one exists
    AccountRecord active = AccountManager::instance()->getActiveAccount(platform);
    if (active.id > 0) {
        for (int i = 0; i < m_accountCombo->count(); ++i) {
            if (m_accountCombo->itemData(i).toInt() == active.id) {
                m_accountCombo->setCurrentIndex(i);
                break;
            }
        }
    }
}
