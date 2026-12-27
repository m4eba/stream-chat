#include <QtTest>
#include <QTimer>
#include "emotes/emote_cache.h"
#include "emotes/twemoji.h"
#include "helpers/desktop_test_harness.h"
#include "services/account_manager.h"
#include "services/chat_connection_manager.h"
#include "services/image_cache.h"
#include "services/message_fragments.h"
#include "ui/add_account_dialog.h"
#include "ui/emote_grid_widget.h"
#include "ui/emote_picker.h"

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
    void cleanup() { app->clear(); }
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
