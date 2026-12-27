#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <QDialogButtonBox>
#include <QTimer>
#include "emotes/emote_cache.h"
#include "emotes/twemoji.h"
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "services/kick_browser_login.h"
#include "services/chat_connection_manager.h"
#include "services/image_cache.h"
#include "services/message_fragments.h"
#include "ui/account_tile.h"
#include "ui/add_account_dialog.h"
#include "ui/emote_grid_widget.h"
#include "ui/emote_picker.h"
#include "ui/kick_session_dialog.h"
#include "ui/settings_dialog.h"

class TestSubscriberEmotes : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    static QJsonObject emote(const QString& id, const QString& name, const QString& owner) {
        const QJsonObject images{{"url_1x", "http://127.0.0.1:1/" + id}};
        return {{"id", id}, {"name", name}, {"owner_name", owner}, {"images", images}};
    }
    static void signIn(int accountId, const QString& token) {
        auto account = AccountDao().getAccountById(accountId);
        account.accessToken = token;
        QVERIFY(AccountManager::instance()->saveAccount(account));
    }
    EmotePicker* picker(int accountId) {
        for (auto* picker : app->window()->findChildren<EmotePicker*>())
            if (picker->accountId() == accountId) return picker;
        return nullptr;
    }
    static void showTab(EmotePicker* picker, const QString& name) {
        auto* bar = picker->findChild<QTabBar*>();
        for (int i = 0; i < bar->count(); ++i) if (bar->tabText(i) == name) bar->setCurrentIndex(i);
    }
    static void showTwitchTab(EmotePicker* picker) { showTab(picker, "Twitch"); }
    static bool hasLabel(QWidget* widget, const QString& text) {
        for (auto* label : widget->findChildren<QLabel*>()) if (label->text() == text) return true;
        return false;
    }
    // Shows something in the top left cell
    static bool drawn(EmoteGridWidget& grid) {
        return grid.grab().toImage().pixelColor(20, 20) != grid.palette().window().color();
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); app->kickWeb = nullptr; }
    void animatedKickEmotesDontVanish() {
        app->files["/kick-emote"] = QByteArray::fromBase64("R0lGODlhCAAIAPAAAP8AAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQACgAAACH/C0ltYWdlTWFnaWNrDmdhbW1hPTAuNDU0NTQ1ACwAAAAACAAIAAACB4SPqcvtXQAAIfkEAAoAAAAh/wtJbWFnZU1hZ2ljaw5nYW1tYT0wLjQ1NDU0NQAsAAAAAAgACACAAP8AAAAAAgeEj6nL7V0AADs=");
        const QUrl url("http://127.0.0.1:1/kick-emote");
        EmoteGridWidget grid;
        grid.resize(300, 100);
        grid.show();
        grid.setEmotes({Emote("1", "kickDance", EmoteProvider::Kick, url, url, url)});  // Not marked as animated
        QTRY_VERIFY(drawn(grid));

        ImageCache::instance()->clear();  // Deletes the animation, as after some seconds without use
        QVERIFY(drawn(grid));
        QTRY_VERIFY(ImageCache::instance()->hasAnimation(url));
        auto* movie = ImageCache::instance()->getAnimation(url);
        QVERIFY(movie);
        movie->stop();  // By a chat that no longer shows it
        QVERIFY(drawn(grid));
        QCOMPARE(movie->state(), QMovie::Running);
    }
    void kickEmotesCanBePickedAndSent() {
        const QUrl url("http://127.0.0.1:1/7");
        const QJsonObject stored{{"timestamp", QDateTime::currentSecsSinceEpoch()},
                                 {"emotes", QJsonArray{Emote("7", "kickDance", EmoteProvider::Kick, url, url, url).toJson()}}};
        const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/emotes";
        QVERIFY(QDir().mkpath(directory));
        QFile file(directory + "/channel_kicker.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(stored).toJson());
        file.close();

        const int account = app->addAccount("viewer", PlatformType::Kick);
        ChatTabManager::instance()->openTab(PlatformType::Kick, "123", "kicker", account);  // Stored by name, not ID
        EmotePicker* emotes = nullptr;
        QTRY_VERIFY(emotes = picker(account));
        emotes->show();
        showTab(emotes, "Kick");
        QVERIFY(hasLabel(emotes, "1 emotes"));
        emotes->hide();
        file.remove();

        QCOMPARE(withEmoteTags("hi kickDance  kickdance", PlatformType::Kick, "kicker"),
                 QString("hi [emote:7:kickDance]  kickdance"));
        QCOMPARE(withEmoteTags("kickDance", PlatformType::Twitch, "kicker"), QString("kickDance"));

        const QString many = QStringList(30, "kickDance").join(' ');  // Kick takes 500 characters
        const QString sent = withEmoteTags(many, PlatformType::Kick, "kicker");
        QVERIFY(sent.size() <= 500 && sent.size() > 480);
        QVERIFY(sent.startsWith("[emote:7:kickDance] ") && sent.endsWith(" kickDance"));
        QCOMPARE(QString(sent).replace("[emote:7:kickDance]", "kickDance"), many);
    }
    void kickSubscriptionsNeedALoginOfTheWebsite() {
        QStringList accountRequests;
        QSet<QString> valid{"good", "unsubscribed"};
        app->kickWeb = [&](const QString& path, const QString& token) -> QByteArray {
            if (!token.isEmpty()) accountRequests << path;
            if (path == "/api/v1/user") return valid.contains(token) ? R"({"id": 5})" : "{}";
            QByteArray sections = R"({"id": "Global", "name": "Global", "emotes": [{"id": 1, "name": "KEKW"}]})";
            if (token == "good")
                sections = R"({"id": 9, "slug": "nana", "user": {"username": "Nana"}, "emotes": [{"id": 2, "name": "nanaHi"}]},)"
                    + sections + R"(,{"id": "Collectibles", "name": "Collectibles", "emotes": [{"id": 3, "name": "rare"}]})";
            if (path == "/emotes/streamer")
                sections = R"({"id": 8, "slug": "streamer", "user": {"username": "Streamer"}, "emotes": [{"id": 4, "name": "kickerYo"}]},)"
                    + sections;
            return "[" + sections + "]";
        };
        auto* cache = EmoteCache::instance();
        auto* accounts = AccountManager::instance();
        const int account = app->addAccount("viewer", PlatformType::Kick);
        QVERIFY(cache->accountNeedsSignIn(account));
        QVERIFY(accountRequests.isEmpty());
        ChatTabManager::instance()->openTab(PlatformType::Kick, "127", "streamer", account);
        QTRY_VERIFY(cache->findEmote("kickerYo", "streamer").isValid());
        EmotePicker* emotes = nullptr;
        QTRY_VERIFY(emotes = picker(account));
        emotes->show();
        showTab(emotes, "Kick");
        QVERIFY(hasLabel(emotes, "2 emotes"));
        auto* signIn = emotes->findChild<QPushButton*>("emoteSignIn");
        QVERIFY(signIn->isVisible());

        bool isSaved = false;
        QTimer::singleShot(300, this, [&isSaved] {
            auto* dialog = qobject_cast<KickSessionDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto* save = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
            const bool wasEnabled = save->isEnabled();
            dialog->findChild<QLineEdit*>("kickSession")->setText(" good ");
            isSaved = !wasEnabled && save->isEnabled();
            save->click();
        });
        signIn->click();
        QTRY_VERIFY(isSaved);
        QTRY_COMPARE(cache->accountEmotes(account).size(), 2);
        QCOMPARE(cache->accountEmotes(account)[0].title, QString("Nana"));
        QCOMPARE(cache->accountEmotes(account)[1].title, QString("Collectibles"));
        QVERIFY(!cache->accountNeedsSignIn(account));
        QCOMPARE(accountRequests, QStringList({"/api/v1/user", "/emotes/kick"}));
        emotes->show();
        showTab(emotes, "Kick");
        QVERIFY(hasLabel(emotes, "4 emotes"));
        QVERIFY(!signIn->isVisible());
        emotes->hide();
        QCOMPARE(withEmoteTags("nanaHi", PlatformType::Kick, "streamer", account), QString("[emote:2:nanaHi]"));
        QCOMPARE(withEmoteTags("nanaHi", PlatformType::Kick, "streamer"), QString("nanaHi"));

        QVERIFY(accounts->setKickSession(account, "unsubscribed"));
        QTRY_VERIFY(cache->accountEmotes(account).isEmpty());
        QVERIFY(!cache->accountNeedsSignIn(account));
        QVERIFY(accounts->setKickSession(account, "expired"));
        QTRY_VERIFY(cache->accountNeedsSignIn(account));
        accountRequests.clear();
        cache->refreshAccountEmotes(account);  // Doesn't try the same login again
        QVERIFY(cache->accountNeedsSignIn(account));
        QTest::qWait(50);
        QVERIFY(accountRequests.isEmpty());
        QVERIFY(accounts->setKickSession(account, "good"));
        QTRY_COMPARE(cache->accountEmotes(account).size(), 2);
        QVERIFY(accounts->setKickSession(account, {}));
        QVERIFY(cache->accountEmotes(account).isEmpty());
        QVERIFY(cache->accountNeedsSignIn(account));
    }
    void loginsOfOtherKickAccountsAreRefused() {
        const QHash<QString, QByteArray> users{{"mine", R"({"id": 5, "username": "VIEWER"})"},
                                               {"other", R"({"id": 6, "username": "Somebody"})"}};
        app->kickWeb = [&](const QString& path, const QString& token) -> QByteArray {
            return path == "/api/v1/user" ? users.value(token, "{}") : "[]";
        };
        const int account = app->addAccount("viewer", PlatformType::Kick);
        KickSessionDialog dialog(account);
        dialog.show();
        auto* status = dialog.findChild<QLabel*>("kickBrowserStatus");
        auto* save = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
        const auto paste = [&](const QString& token) {
            dialog.findChild<QLineEdit*>("kickSession")->setText(token);
            save->click();
        };
        paste("expired");
        QVERIFY(!save->isEnabled());
        QTRY_VERIFY(status->text().contains("doesn't accept"));
        QVERIFY(save->isEnabled());
        paste("other");
        QTRY_VERIFY(status->text().contains("login of Somebody"));
        QVERIFY(dialog.isVisible());
        QVERIFY(AccountDao().kickSession(account).isEmpty());
        paste("mine");
        QTRY_COMPARE(AccountDao().kickSession(account), QString("mine"));
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }
    void accountsShowTheirLoginAndEmotes() {
        app->userEmotes["subscribed"] = {emote("1", "bobHype", "Bob"), emote("2", "zoeWave", "Zoe")};
        app->signInAgain = {"old"};
        app->kickWeb = [](const QString& path, const QString& token) -> QByteArray {
            if (path == "/api/v1/user") return token == "good" ? R"({"id": 5})" : "{}";
            return token == "good" ? R"([{"id": 9, "slug": "nana", "user": {"username": "Nana"}, "emotes": [{"id": 2, "name": "nanaHi"}]}])" : "[]";
        };
        const int twitch = app->addAccount("viewer");
        const int kick = app->addAccount("kickviewer", PlatformType::Kick);
        const auto tile = [this](int account) -> AccountTileWidget* {
            AccountTileWidget* newest = nullptr;  // Replaced ones go a little later
            for (auto* tile : app->window()->findChildren<AccountTileWidget*>())
                if (tile->accountId() == account) newest = tile;
            return newest;
        };
        const auto emotes = [&](int account) { return tile(account)->findChild<QPushButton*>("accountEmotes"); };
        SettingsDialog settings;
        auto* list = settings.findChild<QListWidget*>("linkedAccounts");
        const auto row = [&](const QString& name) { return list->findItems(name, Qt::MatchStartsWith).first()->text(); };

        signIn(twitch, "old");
        QTRY_COMPARE(emotes(twitch)->text(), QString("!"));
        QVERIFY(row("viewer").endsWith("log in once more to allow it"));
        signIn(twitch, "subscribed");
        QTRY_COMPARE(emotes(twitch)->text(), QString("2"));
        QVERIFY(row("viewer").endsWith("2 emotes loaded"));
        QVERIFY(tile(twitch)->findChild<QPushButton*>("accountLogin")->isHidden());

        QCOMPARE(emotes(kick)->text(), QString("!"));
        QVERIFY(row("kickviewer").contains("log in to kick.com for all"));
        KickSessionDialog dialog(kick);
        auto* status = dialog.findChild<QLabel*>("kickEmotesStatus");
        QVERIFY(status->text().startsWith("Not logged in"));
        QVERIFY(AccountManager::instance()->setKickSession(kick, "expired"));
        QCOMPARE(emotes(kick)->text(), QString("…"));
        QTRY_VERIFY(status->text().contains("expired"));
        QCOMPARE(emotes(kick)->text(), QString("!"));
        QVERIFY(row("kickviewer").contains("kick.com login has expired"));
        QVERIFY(AccountManager::instance()->setKickSession(kick, "good"));
        QTRY_COMPARE(emotes(kick)->text(), QString("1"));
        QCOMPARE(status->text(), QString("✓ Logged in to kick.com. Emotes loaded: 1"));
        QVERIFY(row("kickviewer").endsWith("1 emote loaded"));

        // The login of the chat has expired, that of the website still works
        auto* auth = AccountManager::instance()->getAuthProvider(PlatformType::Kick);
        auto account = AccountDao().getAccountById(kick);
        QVERIFY(AccountDao().updateTokens(kick, account.accessToken, {}, QDateTime::currentDateTime().addSecs(-60)));
        emit auth->errorOccurred("rejected");
        auto* logIn = tile(kick)->findChild<QPushButton*>("accountLogin");
        QVERIFY(!logIn->isHidden());
        QCOMPARE(emotes(kick)->text(), QString("1"));
        QVERIFY(row("kickviewer").contains("Login expired"));
        bool isAsked = false;
        QTimer::singleShot(300, this, [&isAsked] {
            auto* login = qobject_cast<AddAccountDialog*>(QApplication::activeModalWidget());
            isAsked = login;
            if (login) login->reject();
        });
        logIn->click();
        QTRY_VERIFY(isAsked);
        bool isEmoteLogin = false;
        QTimer::singleShot(300, this, [&isEmoteLogin] {
            auto* login = qobject_cast<KickSessionDialog*>(QApplication::activeModalWidget());
            isEmoteLogin = login;
            if (login) login->reject();
        });
        emotes(kick)->click();
        QTRY_VERIFY(isEmoteLogin);
    }
    void kickSubscriptionsAreFoundWithoutALogin() {
        QSet<QString> subscribed{"nana"};
        QStringList asked;
        bool isDown = false;
        app->kickWeb = [&](const QString& path, const QString& token) -> QByteArray {
            if (!token.isEmpty()) return "[]";
            if (path.startsWith("/api/v2/channels/")) {
                const QString channel = path.section('/', 4, 4);
                asked << channel + "/" + path.section('/', 6);
                if (isDown) return "blocked";
                // Not shown in the chat, but subscribed all the same
                return subscribed.contains(channel) ? R"({"badges": [{"type": "subscriber", "active": false}]})"
                                                    : R"({"badges": [{"type": "sub_gifter", "active": true}]})";
            }
            const QString channel = path.section('/', -1);
            const int id = channel == "nana" ? 10 : 20;
            const auto emote = [](int id, const QString& name, bool isForSubscribers) {
                return QJsonObject{{"id", id}, {"name", name}, {"subscribers_only", isForSubscribers}};
            };
            return QJsonDocument(QJsonArray{
                QJsonObject{{"id", 9}, {"slug", channel}, {"emotes", QJsonArray{
                    emote(id, channel + "Sub", true), emote(id + 1, channel + "Free", false),
                    emote(id + 2, "sharedSub", true)}}},
                QJsonObject{{"id", "Global"}, {"name", "Global"}, {"emotes", QJsonArray{emote(1, "KEKW", false)}}},
            }).toJson();
        };
        auto* cache = EmoteCache::instance();
        const int account = app->addAccount("Some_Viewer", PlatformType::Kick);
        ChatTabManager::instance()->openTab(PlatformType::Kick, "124", "other", account);
        ChannelStore::instance()->addChannel({PlatformType::Kick, "125"}, "nana", "Nana");
        QTRY_COMPARE(cache->accountEmotes(account).size(), 1);
        QCOMPARE(cache->accountEmotes(account)[0].title, QString("nana"));
        QCOMPARE(cache->accountEmotes(account)[0].emotes.size(), 2);  // nanaFree only works in its chat
        QCOMPARE(cache->accountEmotes(account)[0].emotes[0].code(), QString("nanaSub"));
        QTRY_VERIFY(asked.contains("other/some_viewer"));
        QVERIFY2(asked.size() == 2, qPrintable(asked.join(", ")));

        // The open channel's subscriber emotes are not for this account
        QTRY_VERIFY(cache->findEmote("otherSub", "other").isValid());
        QTRY_VERIFY(!cache->mayUse(cache->findEmote("otherSub", "other"), "other", account));
        QVERIFY(cache->mayUse(cache->findEmote("otherFree", "other"), "other", account));
        QVERIFY(cache->mayUse(cache->findEmote("nanaSub", "other", account), "other", account));
        QCOMPARE(cache->searchEmotes("Sub", "other", 50, account).size(), 2);
        QVERIFY(!cache->findEmote("otherSub", "other", account).isValid());
        QCOMPARE(withEmoteTags("otherSub otherFree sharedSub", PlatformType::Kick, "other", account),
                 QString("otherSub [emote:21:otherFree] [emote:12:sharedSub]"));
        EmotePicker* emotes = nullptr;
        QTRY_VERIFY(emotes = picker(account));
        emotes->show();
        showTab(emotes, "Kick");
        QVERIFY(hasLabel(emotes, "4 emotes"));  // otherFree, nanaSub, its sharedSub and KEKW
        emotes->hide();
        QCOMPARE(asked.size(), 2);  // Not asked for again so soon

        isDown = true;
        ChannelStore::instance()->addChannel({PlatformType::Kick, "126"}, "third", "Third");
        QTRY_COMPARE(asked.size(), 3);
        QTest::qWait(50);
        QCOMPARE(cache->accountEmotes(account).size(), 1);
        ChannelStore::instance()->removeChannel({PlatformType::Kick, "125"});
        QTRY_VERIFY(cache->accountEmotes(account).isEmpty());

        auto renamed = AccountDao().getAccountById(account);
        renamed.username = "renamed";
        QVERIFY(AccountManager::instance()->saveAccount(renamed));
        QTRY_VERIFY(asked.contains("other/renamed"));
    }
    void kickLoginIsTakenFromABrowser() {
        app->kickWeb = [](const QString& path, const QString&) -> QByteArray {
            return path == "/api/v1/user" ? R"({"id": 5, "username": "viewer"})" : "[]";
        };
        QWebSocketServer browser("Browser", QWebSocketServer::NonSecureMode);
        QVERIFY(browser.listen(QHostAddress::LocalHost));
        bool isLoggedIn = false;
        QStringList methods;
        connect(&browser, &QWebSocketServer::newConnection, &browser, [&] {
            auto* socket = browser.nextPendingConnection();
            connect(socket, &QWebSocket::textMessageReceived, socket, [&, socket](const QString& message) {
                methods << QJsonDocument::fromJson(message.toUtf8())["method"].toString();
                QJsonArray cookies{QJsonObject{{"name", "session_token"}, {"value", "other"}, {"domain", "example.com"}}};
                if (isLoggedIn)
                    cookies.append(QJsonObject{{"name", "session_token"}, {"value", "12%7Cabc"}, {"domain", ".127.0.0.1"}});
                socket->sendTextMessage(QJsonDocument(QJsonObject{{"id", 1},
                    {"result", QJsonObject{{"cookies", cookies}}}}).toJson());
            });
        });
        QTemporaryDir directory;
        QFile program(directory.filePath("browser"));
        QVERIFY(program.open(QIODevice::WriteOnly));
        program.write(QString("#!/bin/sh\necho \"$@\" > '%1/arguments'\n[ -e '%1/closed' ] && exit 0\nexec sleep 30\n")
                          .arg(directory.path()).toUtf8());
        program.close();
        QVERIFY(program.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("STREAMCHAT_BROWSER", program.fileName().toUtf8());
        const auto restore = qScopeGuard([] { qunsetenv("STREAMCHAT_BROWSER"); });

        const int account = app->addAccount("viewer", PlatformType::Kick);
        KickSessionDialog dialog(account);
        dialog.show();
        auto* button = dialog.findChild<QPushButton*>("kickBrowserLogin");
        QFile closed(directory.filePath("closed"));
        QVERIFY(closed.open(QIODevice::WriteOnly));
        button->click();
        QTRY_VERIFY(dialog.findChild<QLabel*>("kickBrowserStatus")->text().contains("was closed"));
        QVERIFY(button->isEnabled());
        QVERIFY(closed.remove());

        QFile arguments(directory.filePath("arguments"));
        QVERIFY(arguments.remove());
        QTcpServer taken;  // By another program
        QVERIFY(taken.listen(QHostAddress::LocalHost, 29417));
        button->click();
        QVERIFY(!button->isEnabled());
        QTRY_VERIFY(arguments.size() > 0);
        QVERIFY(arguments.open(QIODevice::ReadOnly));
        const QString line = arguments.readAll();
        const int port = line.section("--remote-debugging-port=", 1).section(' ', 0, 0).toInt();
        QCOMPARE(port, 29418);  // Never 0, which websites notice
        QTcpServer http;
        connect(&http, &QTcpServer::newConnection, &http, [&] {
            auto* socket = http.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->readAll().startsWith("GET /json/version ")) return;
                const QByteArray body = QJsonDocument(QJsonObject{
                    {"webSocketDebuggerUrl", browser.serverUrl().toString() + "/devtools/browser/1"}}).toJson();
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                              QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QVERIFY(http.listen(QHostAddress::LocalHost, port));
        QTRY_VERIFY(methods.contains("Storage.getCookies"));
        QVERIFY(AccountDao().kickSession(account).isEmpty());
        const QString profile = line.section("--user-data-dir=", 1).section(' ', 0, 0);
        QVERIFY(QFileInfo::exists(profile));

        isLoggedIn = true;
        QTRY_COMPARE(AccountDao().kickSession(account), QString("12|abc"));
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QElapsedTimer timer;
        timer.start();
        delete dialog.findChild<KickBrowserLogin*>();
        QVERIFY(timer.elapsed() < 1000);  // This browser ignores that it should close
        QTRY_VERIFY(!QFileInfo::exists(profile));
    }
    void kickSessionsAreReadFromWhatBrowsersCopy() {
        QCOMPARE(KickSessionDialog::tokenFrom("12%7Cabc\n"), QString("12|abc"));
        QCOMPARE(KickSessionDialog::tokenFrom("session_token=12|abc; other=1"), QString("12|abc"));
        QVERIFY(KickSessionDialog::tokenFrom("abc%0d%0aX-Header: 1").isEmpty());
        QVERIFY(KickSessionDialog::tokenFrom("  ").isEmpty());
    }
    void onlyKickAccountsHaveAKickSession() {
        app->addAccount("viewer");
        app->addAccount("kickviewer", PlatformType::Kick);
        SettingsDialog settings;
        auto* list = settings.findChild<QListWidget*>("linkedAccounts");
        auto* button = DesktopTestHarness::button(&settings, "Kick Emotes...");
        QVERIFY(button && !button->isEnabled());
        for (int i = 0; i < list->count(); ++i) {
            list->setCurrentRow(i);
            QCOMPARE(button->isEnabled(), list->item(i)->text().startsWith("kickviewer"));
        }
    }
    void emotesFromOtherChannelsCanBeUsedByTheirAccountOnly() {
        auto* cache = EmoteCache::instance();
        app->userEmotes["subscribed"] = {emote("2", "zoeWave", "Zoe"), emote("1", "bobHype", "Bob"),
                                         emote("3", "PrimeYou", "")};
        const int account = app->addAccount("viewer");
        signIn(account, "subscribed");
        QTRY_COMPARE(cache->accountEmotes(account).size(), 3);
        QStringList titles;
        for (const auto& section : cache->accountEmotes(account)) titles << section.title;
        QCOMPARE(titles, QStringList({"Bob", "Zoe", ""}));
        QVERIFY(!cache->accountNeedsSignIn(account));
        QVERIFY(cache->findEmote("bobHype", "alpha", account).isValid());
        QVERIFY(!cache->findEmote("bobHype", "alpha").isValid());
        QCOMPARE(cache->searchEmotes("BOB", "alpha", 50, account).size(), 1);
        QVERIFY(cache->searchEmotes("BOB", "alpha").isEmpty());

        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        auto* emotes = picker(account);
        QVERIFY(emotes);
        emotes->show();
        showTwitchTab(emotes);
        QVERIFY(hasLabel(emotes, "3 emotes"));
        QVERIFY(!emotes->findChild<QPushButton*>("emoteSignIn")->isVisible());
        emotes->hide();
    }
    void sentMessagesShowTheEmoteButOthersTypingItsNameDoNot() {
        app->userEmotes["subscribed"] = {emote("1", "bobHype", "Bob")};
        const int account = app->addAccount("viewer");
        signIn(account, "subscribed");
        QTRY_COMPARE(EmoteCache::instance()->accountEmotes(account).size(), 1);
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        ConnectionKey key;
        for (const auto& candidate : ChatConnectionManager::instance()->allConnectionKeys())
            if (candidate.accountId == account) key = candidate;

        ChatTabManager::instance()->sendMessage(key, "bobHype hello");
        app->publish("alpha", "bobHype hello");
        auto emoteCounts = [&key] {
            QList<int> counts;
            for (const auto& message : *ChatConnectionManager::instance()->mutableMessages(key)) {
                int count = 0;
                for (const auto& fragment : message.fragments())
                    count += fragment.type == FragmentType::Emote;
                counts.append(count);
            }
            return counts;
        };
        QTRY_COMPARE(emoteCounts(), QList<int>({1, 0}));
    }
    void aSignInWithoutThePermissionAsksForANewOne() {
        app->signInAgain = {"old"};
        app->userEmotes["new"] = {emote("1", "bobHype", "Bob")};
        const int account = app->addAccount("viewer");
        signIn(account, "old");
        auto* cache = EmoteCache::instance();
        QTRY_VERIFY(cache->accountNeedsSignIn(account));
        app->open("alpha", account);
        QTRY_VERIFY(app->connected("alpha", account));
        auto* emotes = picker(account);
        QVERIFY(emotes);
        emotes->show();
        auto* signInButton = emotes->findChild<QPushButton*>("emoteSignIn");
        QVERIFY(!signInButton->isVisible());
        showTwitchTab(emotes);
        QVERIFY(signInButton->isVisible());
        bool dialogShown = false;
        QTimer::singleShot(300, this, [&dialogShown] {
            auto* dialog = qobject_cast<AddAccountDialog*>(QApplication::activeModalWidget());
            dialogShown = dialog;
            if (dialog) dialog->reject();
        });
        signInButton->click();
        QVERIFY(!emotes->isVisible());
        QTRY_VERIFY(dialogShown);

        signIn(account, "new");
        QTRY_VERIFY(cache->findEmote("bobHype", "alpha", account).isValid());
        QVERIFY(!cache->accountNeedsSignIn(account));
        emotes->show();
        showTwitchTab(emotes);
        QVERIFY(emotes->isVisible());
        QVERIFY(!signInButton->isVisible());
        QVERIFY(hasLabel(emotes, "1 emotes"));
        emotes->hide();

        QVERIFY(AccountManager::instance()->deleteAccount(account));
        QVERIFY(cache->accountEmotes(account).isEmpty());
    }
    void emojiUseTheFileNamesOfTwemoji() {
        auto fileName = [](const char* emoji) {
            return Twemoji::findEmoji(QString::fromUtf8(emoji)).first().url.fileName();
        };
        QCOMPARE(fileName("\u2764\uFE0F"), QString("2764.png"));
        QCOMPARE(fileName("\u2764\uFE0F\u200D\U0001F525"), QString("2764-fe0f-200d-1f525.png"));
    }
};
QTEST_MAIN(TestSubscriberEmotes)
#include "test_subscriber_emotes.moc"
