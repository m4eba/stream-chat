#include "kick_session_dialog.h"
#include "services/account_manager.h"
#include "services/kick_browser_login.h"
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <QVBoxLayout>

KickSessionDialog::KickSessionDialog(int accountId, QWidget* parent)
    : QDialog(parent)
    , m_accountId(accountId)
    , m_browserButton(new QPushButton("Log in with a browser window", this))
    , m_status(new QLabel(this))
    , m_tokenEdit(new QLineEdit(this))
{
    const auto account = AccountDao().getAccountById(accountId);
    const bool hasToken = !AccountDao().kickSession(accountId).isEmpty();
    setWindowTitle("Kick Subscriber Emotes");
    setMinimumWidth(460);

    auto* help = new QLabel(QString(
        "<p>Without a login, StreamChat finds your subscriptions among the Kick channels in your list. "
        "Log in to kick.com as <b>%1</b> to get the emotes of all channels you are subscribed to, "
        "and your collectibles.</p>"
        "<p>The login gives full access to your Kick account. StreamChat stores it unencrypted on this "
        "computer and sends it only to kick.com.</p>")
        .arg((account.displayName.isEmpty() ? account.username : account.displayName).toHtmlEscaped()), this);
    help->setWordWrap(true);

    m_browserButton->setObjectName("kickBrowserLogin");
    m_browserButton->setAutoDefault(false);
    connect(m_browserButton, &QPushButton::clicked, this, &KickSessionDialog::openBrowser);
    m_status->setObjectName("kickBrowserStatus");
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
    auto* saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setEnabled(false);
    connect(m_tokenEdit, &QLineEdit::textChanged, saveButton, [saveButton](const QString& text) {
        saveButton->setEnabled(!tokenFrom(text).isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { save(tokenFrom(m_tokenEdit->text())); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (hasToken) {
        auto* removeButton = buttons->addButton("Remove", QDialogButtonBox::DestructiveRole);
        connect(removeButton, &QPushButton::clicked, this, [this] { save({}); });
    }

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(help);
    layout->addWidget(m_browserButton);
    layout->addWidget(m_status);
    layout->addWidget(pasteHelp);
    layout->addWidget(m_tokenEdit);
    layout->addWidget(buttons);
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
    m_browserButton->setEnabled(false);
    m_status->setText("Log in to Kick in the window that opens. It closes by itself afterwards.");
    m_status->show();
    m_login = new KickBrowserLogin(this);
    connect(m_login, &KickBrowserLogin::loggedIn, this, [this](const QString& token) { save(tokenFrom(token)); });
    connect(m_login, &KickBrowserLogin::failed, this, [this](const QString& message) {
        m_login->deleteLater();
        m_browserButton->setEnabled(true);
        m_status->setText(message);
    });
    m_login->start();
}

void KickSessionDialog::save(const QString& token)
{
    if (AccountManager::instance()->setKickSession(m_accountId, token)) accept();
    else QMessageBox::warning(this, windowTitle(), "The login could not be saved.");
}
