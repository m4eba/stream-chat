#include "add_account_dialog.h"
#include "services/account_manager.h"
#include "core/color_utils.h"
#include <QDesktopServices>
#include <QClipboard>
#include <QGuiApplication>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QMessageBox>

const QString AddAccountDialog::PROXY_URL = "http://localhost:8688";

AddAccountDialog::AddAccountDialog(QWidget* parent)
    : QDialog(parent)
    , m_networkManager(new QNetworkAccessManager(this))
    , m_pollTimer(new QTimer(this))
{
    setupUi();

    connect(m_pollTimer, &QTimer::timeout, this, &AddAccountDialog::checkOAuthStatus);
}

void AddAccountDialog::setupUi()
{
    setWindowTitle("Add Account");
    setFixedSize(400, 450);
    setStyleSheet(
        "QDialog { background-color: #18181b; }"
        "QLabel { color: #efeff1; }"
    );

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    m_stackedWidget = new QStackedWidget(this);

    setupPlatformPage();
    setupOAuthPage();

    m_stackedWidget->addWidget(m_platformPage);
    m_stackedWidget->addWidget(m_oauthPage);

    mainLayout->addWidget(m_stackedWidget);
}

void AddAccountDialog::setupPlatformPage()
{
    m_platformPage = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(m_platformPage);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    // Header
    QLabel* iconLabel = new QLabel(m_platformPage);
    iconLabel->setText("👤");
    iconLabel->setStyleSheet("font-size: 48px;");
    iconLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(iconLabel);

    QLabel* titleLabel = new QLabel("Select Platform", m_platformPage);
    titleLabel->setStyleSheet("font-size: 20px; font-weight: bold; color: #efeff1;");
    titleLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(titleLabel);

    QLabel* descLabel = new QLabel("Choose a platform to connect your account", m_platformPage);
    descLabel->setStyleSheet("font-size: 13px; color: #a1a1aa;");
    descLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(descLabel);

    layout->addSpacing(16);

    // Platform buttons
    auto createPlatformButton = [this](const QString& name, const QString& desc, const QString& color, const QString& icon) {
        QPushButton* btn = new QPushButton(m_platformPage);
        btn->setFixedHeight(72);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFlat(true);
        btn->setStyleSheet(QString(
            "QPushButton { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 12px; }"
            "QPushButton:hover { background-color: #3f3f46; border-color: %1; }"
            "QPushButton:pressed { background-color: #52525b; }"
        ).arg(color));

        QHBoxLayout* btnLayout = new QHBoxLayout(btn);
        btnLayout->setContentsMargins(16, 12, 16, 12);
        btnLayout->setSpacing(12);

        QLabel* iconLbl = new QLabel(btn);
        iconLbl->setFixedSize(40, 40);
        iconLbl->setAlignment(Qt::AlignCenter);
        iconLbl->setStyleSheet(QString(
            "background-color: %1; border: none; border-radius: 8px; font-size: 18px; font-weight: bold; color: white;"
        ).arg(color));
        iconLbl->setText(icon);
        btnLayout->addWidget(iconLbl);

        QWidget* textWidget = new QWidget(btn);
        textWidget->setStyleSheet("background: transparent; border: none;");
        QVBoxLayout* textLayout = new QVBoxLayout(textWidget);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(2);

        QLabel* nameLbl = new QLabel(name, textWidget);
        nameLbl->setStyleSheet("font-size: 14px; font-weight: bold; color: #efeff1; background: transparent; border: none;");

        QLabel* descLbl = new QLabel(desc, textWidget);
        descLbl->setStyleSheet("font-size: 11px; color: #71717a; background: transparent; border: none;");

        textLayout->addWidget(nameLbl);
        textLayout->addWidget(descLbl);
        btnLayout->addWidget(textWidget, 1);

        QLabel* arrowLbl = new QLabel(">", btn);
        arrowLbl->setStyleSheet("color: #71717a; font-size: 16px; background: transparent; border: none;");
        btnLayout->addWidget(arrowLbl);

        return btn;
    };

    m_twitchButton = createPlatformButton("Twitch", "Chat in Twitch streams", "#9147ff", "T");
    connect(m_twitchButton, &QPushButton::clicked, this, [this]() { onPlatformSelected(PlatformType::Twitch); });
    layout->addWidget(m_twitchButton);

    m_kickButton = createPlatformButton("Kick", "Chat in Kick streams", "#53fc18", "K");
    connect(m_kickButton, &QPushButton::clicked, this, [this]() { onPlatformSelected(PlatformType::Kick); });
    layout->addWidget(m_kickButton);

    m_youtubeButton = createPlatformButton("YouTube", "Chat in YouTube live streams", "#ff0000", "Y");
    connect(m_youtubeButton, &QPushButton::clicked, this, [this]() { onPlatformSelected(PlatformType::YouTube); });
    layout->addWidget(m_youtubeButton);

    layout->addStretch();
}

void AddAccountDialog::setupOAuthPage()
{
    m_oauthPage = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(m_oauthPage);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    // Back button at top
    m_backButton = new QPushButton("< Back", m_oauthPage);
    m_backButton->setStyleSheet(
        "QPushButton { background: transparent; border: none; color: #a78bfa; font-size: 13px; text-align: left; padding: 0; }"
        "QPushButton:hover { color: #c4b5fd; }"
    );
    connect(m_backButton, &QPushButton::clicked, this, &AddAccountDialog::onBackClicked);
    layout->addWidget(m_backButton);

    layout->addSpacing(16);

    // Platform icon
    m_platformIcon = new QLabel(m_oauthPage);
    m_platformIcon->setFixedSize(80, 80);
    m_platformIcon->setAlignment(Qt::AlignCenter);
    m_platformIcon->setStyleSheet("border-radius: 40px;");
    layout->addWidget(m_platformIcon, 0, Qt::AlignCenter);

    // Title
    m_titleLabel = new QLabel("Connect your account", m_oauthPage);
    m_titleLabel->setStyleSheet("font-size: 18px; font-weight: bold; color: #efeff1;");
    m_titleLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_titleLabel);

    // Description
    m_descriptionLabel = new QLabel(m_oauthPage);
    m_descriptionLabel->setStyleSheet("font-size: 12px; color: #a1a1aa;");
    m_descriptionLabel->setAlignment(Qt::AlignCenter);
    m_descriptionLabel->setWordWrap(true);
    layout->addWidget(m_descriptionLabel);

    layout->addSpacing(24);

    // Connect button
    m_connectButton = new QPushButton("Connect Account", m_oauthPage);
    m_connectButton->setFixedHeight(44);
    m_connectButton->setCursor(Qt::PointingHandCursor);
    m_connectButton->setStyleSheet(
        "QPushButton { background-color: #9147ff; color: white; border: none; border-radius: 8px; "
        "font-size: 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: #7c3aed; }"
        "QPushButton:disabled { background-color: #3f3f46; color: #71717a; }"
    );
    connect(m_connectButton, &QPushButton::clicked, this, &AddAccountDialog::onConnectClicked);
    layout->addWidget(m_connectButton);

    // Copy URL button
    m_copyUrlButton = new QPushButton("Copy Authentication URL", m_oauthPage);
    m_copyUrlButton->setFixedHeight(44);
    m_copyUrlButton->setCursor(Qt::PointingHandCursor);
    m_copyUrlButton->setStyleSheet(
        "QPushButton { background-color: transparent; color: #a78bfa; border: 1px solid #9147ff; "
        "border-radius: 8px; font-size: 14px; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.1); }"
        "QPushButton:disabled { border-color: #3f3f46; color: #71717a; }"
    );
    connect(m_copyUrlButton, &QPushButton::clicked, this, &AddAccountDialog::onCopyUrlClicked);
    layout->addWidget(m_copyUrlButton);

    layout->addSpacing(16);

    // Status label
    m_statusLabel = new QLabel(m_oauthPage);
    m_statusLabel->setStyleSheet("font-size: 12px; color: #71717a;");
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    layout->addStretch();
}

void AddAccountDialog::onPlatformSelected(PlatformType platform)
{
    m_selectedPlatform = platform;

    // Update OAuth page for selected platform
    QString platformName, color, description;

    switch (platform) {
        case PlatformType::Twitch:
            platformName = "Twitch";
            color = "#9147ff";
            description = "Stream Chat will request permission to read and send chat messages on your behalf.";
            break;
        case PlatformType::Kick:
            platformName = "Kick";
            color = "#53fc18";
            description = "Stream Chat will request permission to access your Kick account for chat.";
            break;
        case PlatformType::YouTube:
            platformName = "YouTube";
            color = "#ff0000";
            description = "Stream Chat will request permission to read and post live chat messages.";
            break;
    }

    m_platformIcon->setStyleSheet(QString(
        "background-color: rgba(%1, 0.1); border-radius: 40px; font-size: 32px; font-weight: bold;"
    ).arg(color));
    m_platformIcon->setText(platformName.left(1));

    m_titleLabel->setText(QString("Connect to %1").arg(platformName));
    m_descriptionLabel->setText(description);
    m_statusLabel->clear();
    m_connectButton->setEnabled(true);
    m_copyUrlButton->setEnabled(true);

    m_stackedWidget->setCurrentWidget(m_oauthPage);
}

void AddAccountDialog::onConnectClicked()
{
    m_connectButton->setEnabled(false);
    m_connectButton->setText("Connecting...");
    m_statusLabel->setText("Opening browser...");
    m_statusLabel->setStyleSheet("font-size: 12px; color: #fbbf24;");

    startOAuth();
}

void AddAccountDialog::onCopyUrlClicked()
{
    if (m_authUrl.isEmpty()) {
        // Need to fetch auth URL first
        m_copyUrlButton->setEnabled(false);
        m_statusLabel->setText("Getting auth URL...");

        QString endpoint;
        switch (m_selectedPlatform) {
            case PlatformType::Twitch:
                endpoint = "/twitch/auth/url";
                break;
            case PlatformType::Kick:
                endpoint = "/kick/auth/url";
                break;
            default:
                m_statusLabel->setText("OAuth not implemented for this platform");
                m_statusLabel->setStyleSheet("font-size: 12px; color: #ef4444;");
                m_copyUrlButton->setEnabled(true);
                return;
        }

        QNetworkRequest request{QUrl(PROXY_URL + endpoint)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                m_statusLabel->setText("Failed to get auth URL: " + reply->errorString());
                m_statusLabel->setStyleSheet("font-size: 12px; color: #ef4444;");
                m_copyUrlButton->setEnabled(true);
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject obj = doc.object();

            m_authUrl = obj["url"].toString();
            m_pendingState = obj["state"].toString();

            QClipboard* clipboard = QGuiApplication::clipboard();
            clipboard->setText(m_authUrl);

            m_statusLabel->setText("URL copied! Complete login in browser, then return here.");
            m_statusLabel->setStyleSheet("font-size: 12px; color: #22c55e;");
            m_copyUrlButton->setEnabled(true);

            // Start polling
            m_pollTimer->start(2000);
        });
    } else {
        // Already have URL, just copy it
        QClipboard* clipboard = QGuiApplication::clipboard();
        clipboard->setText(m_authUrl);
        m_statusLabel->setText("URL copied! Complete login in browser, then return here.");
        m_statusLabel->setStyleSheet("font-size: 12px; color: #22c55e;");
    }
}

void AddAccountDialog::onBackClicked()
{
    m_pollTimer->stop();
    m_pendingState.clear();
    m_authUrl.clear();
    m_connectButton->setText("Connect Account");
    m_connectButton->setEnabled(true);
    m_stackedWidget->setCurrentWidget(m_platformPage);
}

void AddAccountDialog::startOAuth()
{
    QString endpoint;
    switch (m_selectedPlatform) {
        case PlatformType::Twitch:
            endpoint = "/twitch/auth/url";
            break;
        case PlatformType::Kick:
            endpoint = "/kick/auth/url";
            break;
        default:
            m_statusLabel->setText("OAuth not implemented for this platform yet");
            m_statusLabel->setStyleSheet("font-size: 12px; color: #ef4444;");
            m_connectButton->setEnabled(true);
            m_connectButton->setText("Connect Account");
            return;
    }

    QNetworkRequest request{QUrl(PROXY_URL + endpoint)};
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            m_statusLabel->setText("Failed to start OAuth: " + reply->errorString());
            m_statusLabel->setStyleSheet("font-size: 12px; color: #ef4444;");
            m_connectButton->setEnabled(true);
            m_connectButton->setText("Connect Account");
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();

        m_authUrl = obj["url"].toString();
        m_pendingState = obj["state"].toString();

        // Open browser
        QDesktopServices::openUrl(QUrl(m_authUrl));

        m_statusLabel->setText("Waiting for authentication...\nComplete login in browser, then return here.");
        m_statusLabel->setStyleSheet("font-size: 12px; color: #fbbf24;");

        // Start polling
        m_pollTimer->start(2000);
    });
}

void AddAccountDialog::checkOAuthStatus()
{
    if (m_pendingState.isEmpty()) {
        m_pollTimer->stop();
        return;
    }

    QString endpoint;
    switch (m_selectedPlatform) {
        case PlatformType::Twitch:
            endpoint = QString("/twitch/auth/status/%1").arg(m_pendingState);
            break;
        case PlatformType::Kick:
            endpoint = QString("/kick/auth/status/%1").arg(m_pendingState);
            break;
        default:
            m_pollTimer->stop();
            return;
    }

    QNetworkRequest request{QUrl(PROXY_URL + endpoint)};
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        if (reply->error() == QNetworkReply::ContentNotFoundError) {
            // State expired
            m_pollTimer->stop();
            m_statusLabel->setText("Authentication session expired. Please try again.");
            m_statusLabel->setStyleSheet("font-size: 12px; color: #ef4444;");
            m_connectButton->setEnabled(true);
            m_connectButton->setText("Connect Account");
            m_pendingState.clear();
            m_authUrl.clear();
            return;
        }

        if (reply->error() != QNetworkReply::NoError) {
            // Other error, keep polling
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject obj = doc.object();

        if (obj["status"].toString() == "complete") {
            m_pollTimer->stop();

            QJsonObject authData = obj["data"].toObject();

            // Save account
            AccountRecord account;
            account.platform = m_selectedPlatform;
            account.userId = authData["user_id"].toString();
            account.username = authData["login"].toString();
            account.displayName = authData["display_name"].toString();
            account.accessToken = authData["access_token"].toString();
            account.refreshToken = authData["refresh_token"].toString();
            account.profileImageUrl = QUrl(authData["profile_image_url"].toString());

            int expiresIn = authData["expires_in"].toInt(3600);
            account.expiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

            // Generate a distinctive bright color for the account
            QList<QColor> existingColors;
            for (const AccountRecord& existing : AccountManager::instance()->getAllAccounts()) {
                if (existing.color.isValid()) {
                    existingColors.append(existing.color);
                }
            }
            account.color = ColorUtils::generateDistinctiveColor(existingColors);

            AccountManager::instance()->saveAccount(account);

            m_statusLabel->setText("Account connected successfully!");
            m_statusLabel->setStyleSheet("font-size: 12px; color: #22c55e;");

            emit accountAdded();

            // Close dialog after brief delay
            QTimer::singleShot(1500, this, &AddAccountDialog::accept);
        }
    });
}
