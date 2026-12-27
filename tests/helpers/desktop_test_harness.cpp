#include "desktop_test_harness.h"
#include "captions/caption_service.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/window_manager.h"
#include "core/shared_network.h"
#include "translation/translation_client.h"
#include "database/database.h"
#include "emotes/emote_cache.h"
#include "ui/player/stream_player_window.h"
#include "ui/split/register_views.h"
#include "vod/storyboards.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxyFactory>
#include <QProcess>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QSqlQuery>
#include <algorithm>

namespace {
class FixtureProxy : public QNetworkProxyFactory {
public:
    FixtureProxy(quint16 http, quint16 chat) : m_http(http), m_chat(chat) {}
    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery& query) override {
        if (query.peerHostName() == "127.0.0.1" &&
            (query.peerPort() == m_chat || query.peerPort() == m_http))
            return {QNetworkProxy::NoProxy};
        return {QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", m_http)};
    }
private:
    quint16 m_http, m_chat;
};
}

DesktopTestHarness::DesktopTestHarness(const QString& persistentRoot)
{
    Q_INIT_RESOURCE(resources);
    m_root = persistentRoot.isEmpty() ? m_temp.path() : persistentRoot;
    QDir().mkpath(m_root);
    qputenv("XDG_CONFIG_HOME", (m_root + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (m_root + "/data").toUtf8());
    QCoreApplication::setOrganizationName("StreamChatTests");
    QCoreApplication::setApplicationName("DesktopWorkflows");
    QApplication::setQuitOnLastWindowClosed(false);
    if (!m_http.listen(QHostAddress::LocalHost) || !m_chat.listen(QHostAddress::LocalHost))
        qFatal("Cannot start desktop workflow fixtures");
    connect(&m_http, &QTcpServer::newConnection, this, &DesktopTestHarness::serveHttp);
    connect(&m_chat, &QWebSocketServer::newConnection, this, &DesktopTestHarness::acceptChat);
    QNetworkProxyFactory::setApplicationProxyFactory(new FixtureProxy(m_http.serverPort(), m_chat.serverPort()));
    qputenv("STREAMCHAT_PROXY_URL", QString("http://127.0.0.1:%1/").arg(m_http.serverPort()).toUtf8());
    qputenv("STREAMCHAT_TWITCH_GQL_URL", QString("http://127.0.0.1:%1/gql").arg(m_http.serverPort()).toUtf8());
    qputenv("STREAMCHAT_KICK_WEB_URL", QString("http://127.0.0.1:%1/kick.com").arg(m_http.serverPort()).toUtf8());
    const auto proxy = QString("http://127.0.0.1:%1").arg(m_http.serverPort()).toUtf8();
    for (const auto* key : {"http_proxy", "https_proxy", "all_proxy", "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY"})
        qputenv(key, proxy);
    qputenv("no_proxy", "");
    qputenv("NO_PROXY", "");
    qputenv("STREAMCHAT_TWITCH_IRC_URL", m_chat.serverUrl().toString().toUtf8());
    if (!Database::instance()->initialize(m_root + "/session.sqlite")) qFatal("Cannot initialize workflow DB");
    auto* settings = SettingsManager::instance();
    settings->setTwitchConnectionDelayMs(0);
    settings->setEnableChatLogging(false);
    settings->setEnableRawLogging(false);
    registerViews();
    m_window = std::make_unique<MainWindow>();
    m_window->setGeometry(20, 20, 1050, 750);
    m_window->show();
}

DesktopTestHarness::~DesktopTestHarness()
{
    m_window.reset();
    for (const auto& client : m_clients) if (client) client->abort();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CaptionService::shutdown();
    Storyboards::shutdown();
    TranslationClient::shutdown();
    EmoteCache::shutdown();
    ChatConnectionManager::shutdown();
    AccountManager::shutdown();
    shutdownSharedNetwork();
    Database::instance()->close();
}

TabChatWidget* DesktopTestHarness::tabs() const { return m_window->findChild<TabChatWidget*>(); }

int DesktopTestHarness::open(const QString& name, int accountId)
{
    return ChatTabManager::instance()->openTab(PlatformType::Twitch, name, name, accountId);
}

int DesktopTestHarness::addAccount(const QString& username, PlatformType platform)
{
    const bool activate = AccountManager::instance()->getActiveAccount(platform).id <= 0;
    AccountRecord account;
    account.platform = platform;
    account.userId = username;
    account.username = username;
    account.displayName = username;
    account.accessToken = "local-fixture-token";
    account.refreshToken = "local-fixture-refresh";
    account.expiresAt = QDateTime::currentDateTimeUtc().addDays(30);
    account.color = QColor("#aabbcc");
    if (!AccountManager::instance()->saveAccount(account)) return 0;
    const int id = AccountDao().getAccountByUserId(platform, username).id;
    if (activate && !AccountManager::instance()->setActiveAccount(platform, id)) return 0;
    return id;
}

void DesktopTestHarness::clear()
{
    WindowManager::instance()->closeAllWindows();
#ifdef HAVE_MULTIMEDIA
    StreamPlayerManager::instance()->closeAllWindows();
#endif
    QSqlQuery query("SELECT id FROM tabs", Database::instance()->db());
    QList<int> ids;
    while (query.next()) ids.append(query.value(0).toInt());
    for (int id : ids) ChatTabManager::instance()->closeTab(id);
    for (const auto& account : AccountManager::instance()->getAllAccounts())
        AccountManager::instance()->deleteAccount(account.id);
    const auto channels = ChannelStore::instance()->channels();
    for (const auto& channel : channels) ChannelStore::instance()->removeChannel(channel.key);
    frames.clear();
    m_live.clear();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

bool DesktopTestHarness::connected(const QString& name, int accountId) const
{
    auto* connection = ChatConnectionManager::instance()->getConnection({PlatformType::Twitch, name, accountId});
    if (!connection || connection->state != ConnectionState::Connected) return false;
    for (const auto& client : m_clients)
        if (client && client->property("channel").toString() == name) return true;
    return false;
}

void DesktopTestHarness::acceptChat()
{
    while (m_chat.hasPendingConnections()) {
        auto* socket = m_chat.nextPendingConnection();
        m_clients.append(socket);
        connect(socket, &QWebSocket::textMessageReceived, this,
                [this, socket](const QString& frame) { receiveChat(socket, frame); });
        connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void DesktopTestHarness::receiveChat(QWebSocket* socket, const QString& frame)
{
    frames.append(frame);
    if (frame.startsWith("NICK ")) {
        socket->setProperty("nick", frame.mid(5));
        socket->sendTextMessage(":tmi.twitch.tv 001 " + frame.mid(5) + " :Welcome");
    } else if (frame.startsWith("JOIN #")) {
        const auto channel = frame.mid(6).trimmed();
        socket->setProperty("channel", channel);
        const auto nick = socket->property("nick").toString();
        socket->sendTextMessage(":" + nick + "!" + nick + "@localhost JOIN #" + channel);
        socket->sendTextMessage("@room-id=" + channel + " :tmi.twitch.tv ROOMSTATE #" + channel);
    }
}

void DesktopTestHarness::publish(const QString& channel, const QString& text, const QString& id, const QString& user)
{
    const auto messageId = id.isEmpty() ? QString("message-%1").arg(++m_messageSequence) : id;
    for (const auto& client : m_clients) {
        if (client && client->property("channel").toString() == channel)
            client->sendTextMessage("@id=" + messageId + ";display-name=" + user + ";user-id=" +
                (user == "Fixture" ? "42" : "id-" + user) + ";tmi-sent-ts=" +
                QString::number(QDateTime::currentMSecsSinceEpoch()) +
                " :" + user.toLower() + "!" + user.toLower() + "@localhost PRIVMSG #" + channel + " :" + text);
    }
}

void DesktopTestHarness::disconnectChat(const QString& channel)
{
    for (const auto& client : m_clients)
        if (client && client->property("channel").toString() == channel) client->close();
}

void DesktopTestHarness::setLive(const QString& channel, bool live)
{
    m_live[channel] = live;
}

void DesktopTestHarness::serveHttp()
{
    while (m_http.hasPendingConnections()) {
        auto* socket = m_http.nextPendingConnection();
        auto bytes = std::make_shared<QByteArray>();
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, socket, [this, socket, bytes]() {
            *bytes += socket->readAll();
            const int bodyBegin = bytes->indexOf("\r\n\r\n") + 4;
            if (bodyBegin < 4) return;
            const int lengthBegin = bytes->toLower().indexOf("content-length:") + 15;
            if (lengthBegin >= 15 && bytes->size() - bodyBegin
                < bytes->mid(lengthBegin, bytes->indexOf('\r', lengthBegin) - lengthBegin).trimmed().toInt()) return;
            disconnect(socket, &QTcpSocket::readyRead, socket, nullptr);
            const auto first = QString::fromUtf8(bytes->split('\n').first()).trimmed();
            httpRequests.append(first);
            const bool tunnel = first.startsWith("CONNECT ");
            const QUrl url(first.section(' ', 1, 1));
            httpBodies[url.path()] = bytes->mid(bodyBegin);
            QJsonObject result{{"data", QJsonArray()}};
            if (url.path().endsWith("/streams")) {
                QJsonObject streams;
                for (const auto& channel : ChannelStore::instance()->channels())
                    if (channel.isLive)
                        streams.insert(channel.name.toLower(),
                                       QJsonObject{{"viewer_count", channel.viewerCount}, {"game_name", channel.gameName},
                                                   {"title", channel.streamTitle}, {"thumbnail_url", channel.thumbnailUrl}});
                for (auto it = m_live.cbegin(); it != m_live.cend(); ++it) {
                    streams.remove(it.key());
                    if (it.value())
                        streams.insert(it.key(), QJsonObject{{"viewer_count", 123}, {"game_name", "Fixture"}, {"title", "Live"}});
                }
                result.insert("streams", streams);
            } else if (url.path().contains("/users/")) {
                const auto name = url.path().section('/', -1);
                result = {{"id", name}, {"login", name}, {"display_name", name}};
            } else if (url.path().contains("/badges/channel/")) {
                result = {{"vip/1", QString("http://127.0.0.1:%1/badge-images/vip").arg(m_http.serverPort())}};
            }
            auto body = QJsonDocument(result).toJson(QJsonDocument::Compact);
            QByteArray status = tunnel ? "502 Blocked" : "200 OK";
            const int bearer = bytes->indexOf("Bearer ");
            const QString token = bearer < 0 ? QString()
                : bytes->mid(bearer + 7, bytes->indexOf("\r\n", bearer) - bearer - 7);
            if (url.path().contains("/twitch/emotes/user/")) {
                if (signInAgain.contains(token)) status = "403 Forbidden";
                else body = QJsonDocument(userEmotes.value(token)).toJson(QJsonDocument::Compact);
            }
            if (url.path() == "/gql" && twitchGql) body = twitchGql(bytes->mid(bodyBegin));
            if (url.path().startsWith("/kick.com/") && kickWeb) body = kickWeb(url.path().mid(9), token);
            if (files.contains(url.path())) body = files.value(url.path());
            socket->write(QByteArray("HTTP/1.1 ") + status +
                "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
    }
}

QPushButton* DesktopTestHarness::button(QWidget* widget, const QString& text)
{
    for (auto* button : widget->findChildren<QPushButton*>()) if (button->text() == text) return button;
    return nullptr;
}

QWidget* DesktopTestHarness::tabHandle(FlowTabBar* bar, int tabId)
{
    for (auto* tab : bar->findChildren<DraggableTabWidget*>()) if (tab->dbId() == tabId) return tab;
    return nullptr;
}

bool DesktopTestHarness::drag(QWidget* source, const QPoint& from, QWidget* target, const QPoint& to, bool cancel)
{
    QTest::qWait(50);
    if (!source || !target || !source->isVisible() || !target->isVisible()) {
        qWarning() << "Drag widgets unavailable:" << source << target
                   << (source && source->isVisible()) << (target && target->isVisible());
        return false;
    }
    const auto start = source->mapToGlobal(from);
    const auto end = target->mapToGlobal(to);
    QStringList args{"mousemove", "--sync", QString::number(start.x()), QString::number(start.y()),
                     "sleep", "0.1", "mousedown", "1", "sleep", "0.1",
                     "mousemove", "--sync", QString::number(start.x() + QApplication::startDragDistance() + 5),
                     QString::number(start.y()), "sleep", "0.3", "mousemove", "--sync",
                     QString::number(end.x()), QString::number(end.y()), "sleep", "0.4"};
    if (cancel) args << "key" << "Escape" << "sleep" << "0.2";
    args << "mouseup" << "1";
    QProcess mouse;
    mouse.start("xdotool", args);
    QElapsedTimer timer;
    timer.start();
    while (mouse.state() != QProcess::NotRunning && timer.elapsed() < 10000) QTest::qWait(10);
    if (mouse.state() != QProcess::NotRunning) { mouse.kill(); mouse.waitForFinished(); return false; }
    QTest::qWait(50);
    const bool success = mouse.exitStatus() == QProcess::NormalExit && mouse.exitCode() == 0;
    if (!success) qWarning().noquote() << "Mouse gesture failed:" << mouse.readAllStandardError();
    return success;
}

QJsonObject DesktopTestHarness::snapshot() const
{
    QSqlQuery schema("SELECT MAX(version) FROM schema_version", Database::instance()->db());
    schema.next();
    QJsonArray tabsJson, accounts;
    for (int id : ChatTabManager::instance()->tabOrder()) {
        const auto* tab = ChatTabManager::instance()->tab(id);
        auto tree = tab->splitTree.toJson();
        auto nodes = tree["nodes"].toArray().toVariantList();
        std::sort(nodes.begin(), nodes.end(), [](const QVariant& a, const QVariant& b) {
            return a.toMap()["id"].toString() < b.toMap()["id"].toString();
        });
        tree["nodes"] = QJsonArray::fromVariantList(nodes);
        tabsJson.append(QJsonObject{{"id", id}, {"name", tabs()->tabBar()->tabName(id)}, {"tree", tree}});
    }
    for (const auto& account : AccountManager::instance()->getAllAccounts())
        accounts.append(QJsonObject{{"id", account.id}, {"username", account.username},
                                    {"active", account.isActive}});
    return {{"tabs", tabsJson}, {"accounts", accounts}, {"fontSize", SettingsManager::instance()->chatFontSize()},
            {"historyLimit", SettingsManager::instance()->messageHistoryLimit()},
            {"schema", schema.value(0).toInt()},
            {"visibleTabCount", tabs()->tabCount()}};
}

QJsonObject DesktopTestHarness::persistedSession(const QString& root, const QString& operation)
{
    QProcess process;
    process.start(QCoreApplication::applicationDirPath() + "/../desktop_session_probe",
                  {root, operation});
    QElapsedTimer timer;
    timer.start();
    while (process.state() != QProcess::NotRunning && timer.elapsed() < 15000) QTest::qWait(10);
    if (process.state() != QProcess::NotRunning) { process.kill(); process.waitForFinished(); return {}; }
    if (process.exitCode() != 0) { qWarning().noquote() << process.readAllStandardError(); return {}; }
    QFile file(root + "/snapshot.json");
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
