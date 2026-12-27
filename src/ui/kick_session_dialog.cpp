#include "kick_session_dialog.h"
#include "core/network_urls.h"
#include "emotes/emote_cache.h"
#include "services/account_manager.h"
#include "services/http_handler.h"
#include "services/kick_browser_login.h"
#include <QDialogButtonBox>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <QVBoxLayout>

KickSessionDialog::KickSessionDialog(int accountId, QWidget* parent)
    : QDialog(parent)
    , m_accountId(accountId)
    , m_emotesStatus(new QLabel(this))
    , m_browserButton(new QPushButton("Log in with a browser window", this))
    , m_status(new QLabel(this))
    , m_tokenEdit(new QLineEdit(this))
{
    const auto account = AccountDao().getAccountById(accountId);
    const bool hasToken = !AccountDao().kickSession(accountId).isEmpty();
    m_name = account.displayName.isEmpty() ? account.username : account.displayName;
    m_userId = account.userId;
    setWindowTitle("Kick Subscriber Emotes");
    setMinimumWidth(460);

    auto* help = new QLabel(QString(
        "<p>Without a login, StreamChat finds your subscriptions among the Kick channels in your list. "
        "Log in to kick.com as <b>%1</b> to get the emotes of all channels you are subscribed to, "
        "and your collectibles.</p>"
        "<p>The login gives full access to your Kick account. StreamChat stores it unencrypted on this "
        "computer and sends it only to kick.com.</p>")
        .arg(m_name.toHtmlEscaped()), this);
    help->setWordWrap(true);

    m_browserButton->setObjectName("kickBrowserLogin");
    m_browserButton->setAutoDefault(false);
    connect(m_browserButton, &QPushButton::clicked, this, &KickSessionDialog::openBrowser);
    m_status->setObjectName("kickBrowserStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    if (KickBrowserLogin::findBrowser().isEmpty()) {
        m_browserButton->setEnabled(false);
        m_status->setText("This needs Chrome, Chromium, Edge, Brave or Vivaldi.");
    }
    m_status->setVisible(!m_status->text().isEmpty());

    auto* pasteHelp = new QLabel(
        "<p>Or copy the login from your own browser: open kick.com, press F12, go to Application "
        "(Firefox: Storage) → Cookies → https://kick.com and copy the value of <b>session_token</b>.</p>", this);
    pasteHelp->setWordWrap(true);

    m_tokenEdit->setObjectName("kickSession");
    m_tokenEdit->setEchoMode(QLineEdit::Password);
    m_tokenEdit->setPlaceholderText(hasToken ? "Saved. Paste a new session_token to replace it" : "session_token");

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    m_saveButton = buttons->button(QDialogButtonBox::Save);
    m_saveButton->setEnabled(false);
    connect(m_tokenEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_saveButton->setEnabled(!tokenFrom(text).isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { check(tokenFrom(m_tokenEdit->text())); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (hasToken) {
        auto* removeButton = buttons->addButton("Remove", QDialogButtonBox::DestructiveRole);
        connect(removeButton, &QPushButton::clicked, this, [this] { save({}); });
    }

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_emotesStatus);
    layout->addWidget(help);
    layout->addWidget(m_browserButton);
    layout->addWidget(m_status);
    layout->addWidget(pasteHelp);
    layout->addWidget(m_tokenEdit);
    layout->addWidget(buttons);

    m_emotesStatus->setObjectName("kickEmotesStatus");
    m_emotesStatus->setWordWrap(true);
    m_emotesStatus->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    connect(EmoteCache::instance(), &EmoteCache::accountEmotesChanged, this, &KickSessionDialog::updateEmotesStatus);
    updateEmotesStatus();
}

void KickSessionDialog::updateEmotesStatus()
{
    using State = AccountEmoteStatus::State;
    const auto status = EmoteCache::instance()->accountEmoteStatus(m_accountId);
    QString text, color = "#fbbf24";
    switch (status.state) {
        case State::Loading: text = "Loading emotes..."; color = "#adadb8"; break;
        case State::Loaded:
            text = QString("✓ Logged in to kick.com. Emotes loaded: %1").arg(status.count);
            color = "#4ade80";
            break;
        case State::NoLogin:
            text = QString("Not logged in to kick.com. Emotes found in your channels: %1").arg(status.count);
            break;
        case State::Rejected: text = "The login of kick.com has expired. Log in again."; color = "#f87171"; break;
        case State::Failed: text = "kick.com could not be reached, so the emotes are not loaded. The login is saved."; break;
    }
    m_emotesStatus->setText(text);
    m_emotesStatus->setStyleSheet(QString("color: %1; font-weight: bold;").arg(color));
}

QString KickSessionDialog::tokenFrom(const QString& text)
{
    QString token = text.trimmed();
    if (token.startsWith("session_token=")) token = token.section('=', 1).section(';', 0, 0);
    token = QUrl::fromPercentEncoding(token.toUtf8());  // Browsers show a | as %7C
    static const QRegularExpression valid("^[\\x21-\\x7e]+$");
    return valid.match(token).hasMatch() ? token : QString();
}

void KickSessionDialog::openBrowser()
{
    showStatus("Log in to Kick in the window that opens. It closes by itself afterwards.", true);
    m_login = new KickBrowserLogin(this);
    connect(m_login, &KickBrowserLogin::loggedIn, this, [this](const QString& token) { check(tokenFrom(token)); });
    connect(m_login, &KickBrowserLogin::failed, this, [this](const QString& message) {
        showStatus(message, false);
    });
    m_login->start();
}

void KickSessionDialog::showStatus(const QString& text, bool isBusy)
{
    if (!isBusy && m_login) {
        m_login->deleteLater();
        m_login = nullptr;
    }
    m_browserButton->setEnabled(!isBusy && !KickBrowserLogin::findBrowser().isEmpty());
    m_tokenEdit->setEnabled(!isBusy);
    m_saveButton->setEnabled(!isBusy && !tokenFrom(m_tokenEdit->text()).isEmpty());
    m_status->setText(text);
    m_status->show();
}

void KickSessionDialog::check(const QString& token)
{
    showStatus("Checking the login...", true);
    HttpHandler::instance()->getImpersonatedAs(token, kickWebBaseUrl() + "/api/v1/user", this,
        [this, token](HttpHandler::Result result, const QByteArray& response) {
        const auto document = QJsonDocument::fromJson(response);
        // Not an answer about the login. The emotes may load all the same
        if (result != HttpHandler::Result::Success || !document.isObject()) return save(token);

        const auto user = document.object();
        const QString name = user["username"].toString();
        if (user.isEmpty())
            showStatus("Kick doesn't accept this login. It may have expired, or not all of it was copied.", false);
        else if (!name.isEmpty() && name.compare(m_name, Qt::CaseInsensitive) != 0 && user["id"].toVariant().toString() != m_userId)
            showStatus(QString("This is the login of %1. Log in to kick.com as %2.").arg(name, m_name), false);
        else
            save(token);
    });
}

void KickSessionDialog::save(const QString& token)
{
    if (AccountManager::instance()->setKickSession(m_accountId, token)) accept();
    else showStatus("The login could not be saved.", false);
}
