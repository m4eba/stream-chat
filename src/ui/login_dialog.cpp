#include "login_dialog.h"
#include "services/account_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDesktopServices>
#include <QRandomGenerator>

LoginDialog::LoginDialog(QWidget* parent)
    : QDialog(parent)
    , m_platformCombo(new QComboBox(this))
    , m_statusLabel(new QLabel(this))
    , m_loginButton(new QPushButton("Login", this))
    , m_cancelButton(new QPushButton("Cancel", this))
{
    setWindowTitle("Add Account");
    setModal(true);
    setMinimumWidth(350);

    QVBoxLayout* layout = new QVBoxLayout(this);

    // Platform selector
    QLabel* platformLabel = new QLabel("Select Platform:", this);
    layout->addWidget(platformLabel);

    m_platformCombo->addItem("Twitch", static_cast<int>(PlatformType::Twitch));
    m_platformCombo->addItem("Kick (Read Only)", static_cast<int>(PlatformType::Kick));
    layout->addWidget(m_platformCombo);

    // Status
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setStyleSheet("padding: 10px; color: #888888;");
    layout->addWidget(m_statusLabel);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_cancelButton);
    buttonLayout->addWidget(m_loginButton);
    layout->addLayout(buttonLayout);

    setLayout(layout);

    // Connections
    connect(m_platformCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LoginDialog::onPlatformChanged);
    connect(m_loginButton, &QPushButton::clicked, this, &LoginDialog::onLoginClicked);
    connect(m_cancelButton, &QPushButton::clicked, this, &LoginDialog::onCancelClicked);

    onPlatformChanged(0);
}

PlatformType LoginDialog::selectedPlatform() const
{
    return static_cast<PlatformType>(m_platformCombo->currentData().toInt());
}

void LoginDialog::onPlatformChanged(int index)
{
    PlatformType platform = static_cast<PlatformType>(m_platformCombo->itemData(index).toInt());

    switch (platform) {
        case PlatformType::Twitch:
            m_statusLabel->setText("Click Login to authenticate with Twitch.\n"
                                   "A browser window will open for you to authorize the app.");
            m_loginButton->setEnabled(true);
            break;
        case PlatformType::Kick:
            m_statusLabel->setText("Kick authentication is not yet supported.\n"
                                   "You can still view Kick chats without logging in.");
            m_loginButton->setEnabled(false);
            break;
        case PlatformType::YouTube:
            m_statusLabel->setText("YouTube authentication is not yet supported.");
            m_loginButton->setEnabled(false);
            break;
    }
}

void LoginDialog::onLoginClicked()
{
    PlatformType platform = selectedPlatform();
    AuthProvider* provider = AccountManager::instance()->getAuthProvider(platform);

    if (provider) {
        QString state = QString::number(QRandomGenerator::global()->generate());
        QUrl authUrl = provider->getAuthorizationUrl(state);

        if (authUrl.isValid()) {
            m_statusLabel->setText("Opening browser...\n"
                                   "Please complete the login in your browser.");
            QDesktopServices::openUrl(authUrl);

            // Note: In a real implementation, you would need a local HTTP server
            // to receive the OAuth callback, or use device flow authentication.
            // For now, this is a simplified version.
        }
    }

    // For demo purposes, close the dialog
    // In production, you'd wait for the callback
    reject();
}

void LoginDialog::onCancelClicked()
{
    reject();
}
