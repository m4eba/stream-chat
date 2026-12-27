#include "core/network_urls.h"
#include "add_account_dialog.h"
#include "services/account_manager.h"
#include "services/login_callback_server.h"
#include "core/color_utils.h"
#include <QDesktopServices>
#include <QClipboard>
#include <QGuiApplication>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace {
constexpr int LoginTimeoutMs = 10 * 60 * 1000;  // As long as the proxy keeps a login
}

AddAccountDialog::AddAccountDialog(QWidget* parent)
    : QDialog(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
    setupUi();
}

AddAccountDialog::AddAccountDialog(const AccountRecord& account, QWidget* parent)
    : AddAccountDialog(parent)
{
    m_reauthenticate = account;
    if (account.username.isEmpty()) m_reauthenticate.username = account.displayName;  // Kick logins had none
    setWindowTitle("Reauthenticate Account");
    onPlatformSelected(account.platform);
    m_descriptionLabel->setText(QString("Sign in as %1 again. The account keeps its settings and channels.")
                                    .arg(m_reauthenticate.username));
    m_backButton->hide();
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
        default:
            return;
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
    showStatus("Opening browser...", "#fbbf24");

    startLogin([this] {
        QDesktopServices::openUrl(QUrl(m_authUrl));
        showStatus("Waiting for authentication...\nComplete login in browser, then return here.", "#fbbf24");
        m_copyUrlButton->setEnabled(true);  // For another browser than the one that opened
    });
    if (m_callbackServer) m_connectButton->setText("Connecting...");  // Else it already failed
}

void AddAccountDialog::onCopyUrlClicked()
{
    const auto copyUrl = [this] {
        QGuiApplication::clipboard()->setText(m_authUrl);
        showStatus("URL copied! Open it in a browser on this computer, then return here.", "#22c55e");
        m_copyUrlButton->setEnabled(true);
    };
    if (!m_authUrl.isEmpty()) {
        copyUrl();
        return;
    }
    showStatus("Getting auth URL...", "#71717a");
    startLogin(copyUrl);
}

void AddAccountDialog::onBackClicked()
{
    endLogin();
    m_stackedWidget->setCurrentWidget(m_platformPage);
}

void AddAccountDialog::showStatus(const QString& text, const QString& color)
{
    m_statusLabel->setText(text);
    m_statusLabel->setStyleSheet(QString("font-size: 12px; color: %1;").arg(color));
}

void AddAccountDialog::startLogin(const std::function<void()>& urlReady)
{
    endLogin();
    m_connectButton->setEnabled(false);
    m_copyUrlButton->setEnabled(false);

    m_callbackServer = new LoginCallbackServer(this);
    if (!m_callbackServer->listen()) {
        failLogin("Cannot receive the login: no free local port.");
        return;
    }
    connect(m_callbackServer, &LoginCallbackServer::codeReceived, this, &AddAccountDialog::redeemCode);
    connect(m_callbackServer, &LoginCallbackServer::failed, this, [this](const QString& error) {
        failLogin(error == "access_denied" ? "The login was declined." : "Login failed. Please try again.");
    });
    QTimer::singleShot(LoginTimeoutMs, m_callbackServer, [this] {
        failLogin("Authentication session expired. Please try again.");
    });

    auto* reply = post("/auth/url", {{"app_port", m_callbackServer->port()}});
    // Going back deletes the server, and with it this connection
    connect(reply, &QNetworkReply::finished, m_callbackServer, [this, reply, urlReady] {
        const QJsonObject login = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            failLogin("Failed to start the login: " + reply->errorString());
            return;
        }
        m_authUrl = login["url"].toString();
        m_state = login["state"].toString();
        m_callbackServer->setState(m_state);
        urlReady();
    });
}

void AddAccountDialog::endLogin()
{
    if (m_callbackServer) {
        m_callbackServer->disconnect();
        m_callbackServer->deleteLater();
        m_callbackServer = nullptr;
    }
    m_authUrl.clear();
    m_state.clear();
    m_connectButton->setText("Connect Account");
    m_connectButton->setEnabled(true);
    m_copyUrlButton->setEnabled(true);
}

void AddAccountDialog::failLogin(const QString& message)
{
    endLogin();
    showStatus(message, "#ef4444");
}

QNetworkReply* AddAccountDialog::post(const QString& path, const QJsonObject& body)
{
    const QString platform = m_selectedPlatform == PlatformType::Kick ? "/kick" : "/twitch";
    QNetworkRequest request{QUrl(apiProxyBaseUrl() + platform + path)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto* reply = m_networkManager->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    return reply;
}

void AddAccountDialog::redeemCode(const QString& code)
{
    auto* reply = post("/auth/token", {{"state", m_state}, {"code", code}});
    connect(reply, &QNetworkReply::finished, m_callbackServer, [this, reply] {
        const QJsonObject authData = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || authData["access_token"].toString().isEmpty() ||
            authData["user_id"].toString().isEmpty()) {
            failLogin("Login failed. Please try again.");
            return;
        }
        if (m_reauthenticate.id > 0 && authData["user_id"].toString() != m_reauthenticate.userId) {
            failLogin(QString("You signed in as %1 instead of %2. Switch accounts in the browser, or copy the URL "
                              "to another browser.").arg(authData["login"].toString(), m_reauthenticate.username));
            return;
        }
        endLogin();
        saveAccount(authData);
    });
}

void AddAccountDialog::saveAccount(const QJsonObject& authData)
{
    AccountRecord account;
    account.platform = m_selectedPlatform;
    account.userId = authData["user_id"].toString();
    account.username = authData["login"].toString();
    account.displayName = authData["display_name"].toString();
    account.accessToken = authData["access_token"].toString();
    account.refreshToken = authData["refresh_token"].toString();
    account.profileImageUrl = QUrl(authData["profile_image_url"].toString());
    account.expiresAt = QDateTime::currentDateTime().addSecs(authData["expires_in"].toInt(3600));

    const AccountRecord known = AccountDao().getAccountByUserId(account.platform, account.userId);
    if (known.id > 0) {
        account.isActive = known.isActive;
        account.color = known.color;
    } else {
        // Generate a distinctive bright color for the account
        QList<QColor> existingColors;
        for (const AccountRecord& existing : AccountManager::instance()->getAllAccounts()) {
            if (existing.color.isValid()) existingColors.append(existing.color);
        }
        account.color = ColorUtils::generateDistinctiveColor(existingColors);
    }

    AccountManager::instance()->saveAccount(account);

    m_connectButton->setEnabled(false);
    m_copyUrlButton->setEnabled(false);
    showStatus("Account connected successfully!", "#22c55e");
    emit accountAdded();

    // Close dialog after brief delay
    QTimer::singleShot(1500, this, &AddAccountDialog::accept);
}
