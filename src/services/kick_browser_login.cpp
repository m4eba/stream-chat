#include "kick_browser_login.h"
#include "core/find_program.h"
#include "core/logging.h"
#include "core/network_urls.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTcpServer>

namespace {
constexpr int POLL_MS = 1000;
constexpr int MAX_POLLS_TO_CONNECT = 30;
constexpr int EXIT_MS = 3000;
constexpr int FIRST_PORT = 29417;
constexpr int PORTS_TO_TRY = 20;

// Not 0, with which the browser would choose one: it then tells websites that a program controls it
// (navigator.webdriver), and bot protection like that of Kick may refuse the login
int freePort()
{
    for (int port = FIRST_PORT; port < FIRST_PORT + PORTS_TO_TRY; ++port)
        if (QTcpServer().listen(QHostAddress::LocalHost, port)) return port;
    return 0;
}

QString profileTemplate()
{
#ifdef Q_OS_LINUX
    // Chromium from a snap has a /tmp of its own. This folder is the same for both
    const bool isChromium = QFileInfo(KickBrowserLogin::findBrowser()).fileName().startsWith("chromium");
    const QString shared = QDir::homePath() + "/snap/chromium/common";
    if (isChromium && QFileInfo::exists("/snap/bin/chromium") && QDir().mkpath(shared))
        return shared + "/streamchat-XXXXXX";
#endif
    return QDir::tempPath() + "/streamchat-XXXXXX";
}
}

KickBrowserLogin::KickBrowserLogin(QObject* parent)
    : QObject(parent)
    , m_profile(std::make_shared<QTemporaryDir>(profileTemplate()))
    , m_process(new QProcess(this))
{
    m_process->setStandardOutputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    m_socket.setProxy(QNetworkProxy::NoProxy);
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_timer.setInterval(POLL_MS);
    connect(&m_timer, &QTimer::timeout, this, &KickBrowserLogin::poll);
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &KickBrowserLogin::readCookies);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) fail("The browser could not be started.");
    });
    connect(m_process, &QProcess::finished, this, [this] { fail("The browser was closed before you were logged in."); });
}

KickBrowserLogin::~KickBrowserLogin()
{
    m_isDone = true;
    disconnect(m_process, nullptr, this, nullptr);
    disconnect(&m_socket, nullptr, this, nullptr);
    if (m_process->state() == QProcess::NotRunning) return;
    // The profile can only be deleted once the browser no longer writes to it. When the app
    // quits before that, it kills the browser
    m_process->setParent(QCoreApplication::instance());
    connect(m_process, &QProcess::finished, m_process, [process = m_process, profile = m_profile] { process->deleteLater(); });
    QTimer::singleShot(EXIT_MS, m_process, &QProcess::kill);
    if (m_socket.state() == QAbstractSocket::ConnectedState) {
        m_socket.sendTextMessage(R"({"id":2,"method":"Browser.close"})");
        m_socket.flush();
    } else {
        m_process->terminate();
    }
}

QString KickBrowserLogin::findBrowser()
{
    const QString chosen = qEnvironmentVariable("STREAMCHAT_BROWSER");
    if (!chosen.isEmpty()) return chosen;
#if defined(Q_OS_WIN)
    for (const char* root : {"PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA"}) {
        for (const char* path : {"/Google/Chrome/Application/chrome.exe", "/Microsoft/Edge/Application/msedge.exe",
                                 "/BraveSoftware/Brave-Browser/Application/brave.exe",
                                 "/Vivaldi/Application/vivaldi.exe", "/Chromium/Application/chrome.exe"}) {
            const QString program = qEnvironmentVariable(root) + path;
            if (QFileInfo(program).isExecutable()) return program;
        }
    }
#elif defined(Q_OS_MACOS)
    for (const char* name : {"Google Chrome", "Microsoft Edge", "Brave Browser", "Vivaldi", "Chromium"}) {
        const QString program = QString("/Applications/%1.app/Contents/MacOS/%1").arg(name);
        if (QFileInfo(program).isExecutable()) return program;
    }
#else
    for (const char* name : {"google-chrome-stable", "google-chrome", "chromium", "chromium-browser", "brave-browser",
                             "microsoft-edge-stable", "vivaldi-stable"}) {
        const QString program = findProgram(name);
        if (!program.isEmpty()) return program;
    }
#endif
    return {};
}

void KickBrowserLogin::start()
{
    if (!m_profile->isValid()) {
        fail("No folder for the browser's data could be created.");
        return;
    }
    m_port = freePort();
    if (m_port == 0) {
        fail("No port for the browser is free.");
        return;
    }
    m_process->start(findBrowser(), {"--user-data-dir=" + m_profile->path(),
                                    QString("--remote-debugging-port=%1").arg(m_port),
                                    "--no-first-run", "--no-default-browser-check", "--disable-sync",
                                    "--new-window", kickWebBaseUrl() + "/login"});
    m_timer.start();
}

void KickBrowserLogin::poll()
{
    if (m_socket.state() == QAbstractSocket::ConnectedState) {
        m_socket.sendTextMessage(R"({"id":1,"method":"Storage.getCookies"})");
        return;
    }
    if (++m_polls > MAX_POLLS_TO_CONNECT) {
        fail("The browser does not answer.");
        return;
    }
    if (m_socket.state() == QAbstractSocket::UnconnectedState) connectToBrowser();
}

void KickBrowserLogin::connectToBrowser()
{
    QNetworkRequest request(QUrl(QString("http://127.0.0.1:%1/json/version").arg(m_port)));
    request.setTransferTimeout(POLL_MS);
    QNetworkReply* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QUrl url(QJsonDocument::fromJson(reply->readAll())["webSocketDebuggerUrl"].toString());
        if (!m_isDone && url.isValid() && m_socket.state() == QAbstractSocket::UnconnectedState) m_socket.open(url);
    });
}

void KickBrowserLogin::readCookies(const QString& message)
{
    if (m_isDone) return;
    const auto cookies = QJsonDocument::fromJson(message.toUtf8())["result"]["cookies"].toArray();
    const QString host = QUrl(kickWebBaseUrl()).host();
    for (const auto& value : cookies) {
        const auto cookie = value.toObject();
        QString domain = cookie["domain"].toString();
        if (domain.startsWith('.')) domain.remove(0, 1);
        const QString token = cookie["value"].toString();
        if (cookie["name"].toString() != "session_token" || domain != host || token.isEmpty()) continue;
        m_isDone = true;
        m_timer.stop();
        emit loggedIn(token);
        return;
    }
}

void KickBrowserLogin::fail(const QString& message)
{
    if (m_isDone) return;
    m_isDone = true;
    m_timer.stop();
    qCDebug(lcAuth) << "[KickBrowserLogin]" << message;
    emit failed(message);
}
