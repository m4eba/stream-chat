#include <QtTest>
#include <QClipboard>
#include "helpers/desktop_test_harness.h"
#include "helpers/fake_claude.h"
#include "emotes/emote_cache.h"
#include "services/channel_store.h"
#include "translation/input_translator.h"
#include "ui/chat_input.h"
#include "ui/language_chip.h"

class TestInputTranslation : public QObject {
    Q_OBJECT
    const QString TRANSLATION = "こんにちは、みなさん";
    const QString TRANSLATION_FOR_BOB = "@bob " + TRANSLATION;
    std::unique_ptr<DesktopTestHarness> app;
    int m_account = 0;

    template <typename Widget>
    Widget* find(const QString& name) {
        for (auto* widget : app->window()->findChildren<Widget*>(name)) if (widget->isVisible()) return widget;
        return nullptr;
    }
    EmoteTextEdit* edit() { return find<EmoteTextEdit>("chatMessageInput"); }
    QString status() { return find<QLabel>("inputTranslation")->text(); }
    void write(const QString& message) {
        QTest::keyClicks(edit(), message);
        QTest::keyClick(edit(), Qt::Key_Return);
    }
    QStringList sent() const {
        QStringList messages;
        for (const QString& frame : app->frames)
            if (frame.contains("PRIVMSG")) messages.append(frame.section(" :", 1).trimmed());
        return messages;
    }
    static void setLanguage(const QString& code) {
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "alpha"}, true, 5, {}, {}, {}, code);
    }
    void picture(const QString& name) {
        const QString folder = qEnvironmentVariable("STREAMCHAT_TEST_PICTURES");
        if (folder.isEmpty()) return;
        QTest::qWait(50);  // For the layout
        QVERIFY(app->window()->grab().save(folder + "/" + name + ".png"));
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void init() {
        useFakeClaude(app->root(), R"(["こんにちは、みなさん"])");
        m_account = app->addAccount("viewer");
        app->open("alpha", m_account);
        QTRY_VERIFY(app->connected("alpha", m_account));
        QTRY_VERIFY(edit() && edit()->isEnabled());
        app->frames.clear();
        setLanguage("ja");
        SettingsManager::instance()->setTranslatesInput(PlatformType::Twitch, "alpha", true);
    }
    void cleanup() {
        SettingsManager::instance()->setTranslatesInput(PlatformType::Twitch, "alpha", false);
        SettingsManager::instance()->setInputLanguage(PlatformType::Twitch, "alpha", {});
        app->clear();
    }

    void onlyTheTextIsTranslated() {
        const auto split = [](const QString& message) {
            const auto parts = InputTranslator::split(message, [](const QString& word) { return word == "Kappa"; });
            return QStringList{parts.before, parts.text, parts.after};
        };
        QCOMPARE(split("hello you"), QStringList({"", "hello you", ""}));
        QCOMPARE(split("@bob Kappa hello Kappa you :) Kappa"), QStringList({"@bob Kappa ", "hello Kappa you", " :) Kappa"}));
        QCOMPARE(split("Kappa 123 https://a.b"), QStringList({"Kappa 123 https://a.b", "", ""}));
        QCOMPARE(split("/me hello"), QStringList({"/me hello", "", ""}));
        QCOMPARE(split("!join now"), QStringList({"!join now", "", ""}));
    }
    void theLanguageIsThatOfTheStreamUntilOneIsChosen() {
        const ChannelKey channel{PlatformType::Twitch, "alpha"};
        QCOMPARE(LanguageChip::language(channel, "alpha"), QString("Japanese"));
        ChannelStore::instance()->setLiveStatus(channel, false, 0);  // Offline
        QCOMPARE(LanguageChip::language(channel, "alpha"), QString("Japanese"));
        setLanguage("ko");
        QCOMPARE(LanguageChip::language(channel, "alpha"), QString("Korean"));
        SettingsManager::instance()->setInputLanguage(PlatformType::Twitch, "alpha", "French");
        QCOMPARE(LanguageChip::language(channel, "alpha"), QString("French"));
        QCOMPARE(SettingsManager::languageName("other"), QString());
    }
    void enterTranslatesAndEnterAgainSends() {
        picture("empty");
        QCOMPARE(find<QPushButton>("chatSend")->text(), QString("Translate"));
        const int top = edit()->mapTo(app->window(), QPoint()).y() - find<QLabel>("inputTranslation")->parentWidget()->height();
        write("@bob hello everyone");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION_FOR_BOB);
        QCOMPARE(sent(), QStringList());
        QCOMPARE(status(), QString("You wrote: @bob hello everyone"));
        QCOMPARE(find<QPushButton>("chatSend")->text(), QString("Chat"));
        QTest::qWait(50);  // For the layout
        QCOMPARE(edit()->mapTo(app->window(), QPoint()).y() - find<QLabel>("inputTranslation")->parentWidget()->height(), top);
        picture("translated");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({TRANSLATION_FOR_BOB}));
        QCOMPARE(edit()->toMessageText(), QString());
        QCOMPARE(find<QPushButton>("chatSend")->text(), QString("Translate"));
        QVERIFY(!find<QPushButton>("inputTranslationUndo"));
    }
    void theTranslationCanBeEdited() {
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        QTest::keyClicks(edit(), "!");
        QCOMPARE(status(), QString("You wrote: hello"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({TRANSLATION + "!"}));
    }
    void undoBringsTheTextBackAndKeepsTheTranslation() {
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        QTest::keyClick(edit(), Qt::Key_Escape);
        QCOMPARE(edit()->toMessageText(), QString("hello"));
        useFakeClaude(app->root(), "[]");  // Isn't asked again
        QTest::keyClick(edit(), Qt::Key_Return);
        QCOMPARE(edit()->toMessageText(), TRANSLATION);
        QTest::mouseClick(find<QPushButton>("inputTranslationUndo"), Qt::LeftButton);
        QCOMPARE(edit()->toMessageText(), QString("hello"));
        QCOMPARE(sent(), QStringList());
    }
    void ctrlZUndoesTheEditsAndThenTheTranslation() {
        write("hello everyone");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        QTest::keyClicks(edit(), "!");
        QTest::keySequence(edit(), QKeySequence::Undo);
        QCOMPARE(edit()->toMessageText(), TRANSLATION);
        QCOMPARE(status(), QString("You wrote: hello everyone"));
        QTest::keySequence(edit(), QKeySequence::Undo);
        QCOMPARE(edit()->toMessageText(), QString("hello everyone"));
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
        QTest::keySequence(edit(), QKeySequence::Undo);
        QCOMPARE(edit()->toMessageText(), QString("hello everyone"));
        QCOMPARE(sent(), QStringList());
    }
    void aNewMessageOverTheTranslationIsTranslated_data() {
        QTest::addColumn<bool>("isPasted");
        QTest::newRow("typed") << false;
        QTest::newRow("pasted") << true;
    }
    void aNewMessageOverTheTranslationIsTranslated() {
        QFETCH(bool, isPasted);
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        // Changing nearly all of it is still an edit
        edit()->moveCursor(QTextCursor::Start);
        edit()->moveCursor(QTextCursor::Right);
        edit()->moveCursor(QTextCursor::End, QTextCursor::KeepAnchor);
        QTest::keyClicks(edit(), "x");
        QCOMPARE(status(), QString("You wrote: hello"));

        QTest::keySequence(edit(), QKeySequence::SelectAll);
        if (isPasted) {
            QGuiApplication::clipboard()->setText("good morning");
            QTest::keySequence(edit(), QKeySequence::Paste);
        } else {
            QTest::keyClicks(edit(), "good morning");
        }
        QCOMPARE(edit()->toMessageText(), QString("good morning"));
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(status(), QString("You wrote: good morning"));
        QCOMPARE(sent(), QStringList());
    }
    void holdingEnterDoesNotSend() {
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        QKeyEvent repeated(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, "\r", true);
        QApplication::sendEvent(edit(), &repeated);
        QCOMPARE(edit()->toMessageText(), TRANSLATION);
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({TRANSLATION}));
    }
    void escapeStopsTheTranslation() {
        write("hello");
        QCOMPARE(status(), QString("Translating… Esc stops it"));
        QTest::keyClick(edit(), Qt::Key_Escape);
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
        QTest::qWait(1000);
        QCOMPARE(edit()->toMessageText(), QString("hello"));
    }
    void escapeStopsTheTranslationWithACompletion() {
        QVERIFY(QMetaObject::invokeMethod(EmoteCache::instance(), "on7TVEmoteAdded", Qt::DirectConnection,
            Q_ARG(QString, "alpha"),
            Q_ARG(Emote, Emote("e1", "helloCat", EmoteProvider::SevenTV, QUrl("https://emotes.test/1")))));
        QTest::keyClicks(edit(), "hello");
        QCOMPARE(edit()->ghostText(), QString("Cat"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QCOMPARE(edit()->ghostText(), QString());
        QTest::keyClick(edit(), Qt::Key_Escape);
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
    }
    void showingEmotesAsTextKeepsTheOriginal() {
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        for (int i = 0; i < 2; ++i) edit()->setRichMode(!edit()->richMode());
        QCOMPARE(status(), QString("You wrote: hello"));
        QTest::keyClick(edit(), Qt::Key_Escape);
        QCOMPARE(edit()->toMessageText(), QString("hello"));
    }
    void anUnchangedTextIsOnlySentWithTheNextEnter() {
        useFakeClaude(app->root(), R"([""])");
        write("hello");
        QTRY_COMPARE(status(), QString("Not translated, it seems to be in Japanese. Enter sends it"));
        QCOMPARE(sent(), QStringList());
        QTest::keyClicks(edit(), "!");  // Has to be translated again
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_VERIFY(status().startsWith("Not translated"));
        SettingsManager::instance()->setInputLanguage(PlatformType::Twitch, "alpha", "French");
        QCOMPARE(status(), QString("Enter translates, Enter again sends"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_VERIFY(status().startsWith("Not translated"));
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({"hello!"}));
    }
    void theButtonNoticesWhatNothingSignals() {  // Such as an installed program
        SettingsManager::instance()->setTranslatesInput(PlatformType::Twitch, "alpha", false);
        const QByteArray key = qgetenv("OPENAI_API_KEY");
        const auto guard = qScopeGuard([key] {
            if (key.isEmpty()) qunsetenv("OPENAI_API_KEY");
            else qputenv("OPENAI_API_KEY", key);
        });
        qunsetenv("OPENAI_API_KEY");
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::OpenAiApi);
        auto* button = find<QPushButton>("inputTranslate");
        QTRY_VERIFY(!button->isEnabled());
        qputenv("OPENAI_API_KEY", "key");
        QVERIFY(!button->isEnabled());
        QEvent enter(QEvent::Enter);
        QApplication::sendEvent(button, &enter);
        QVERIFY(button->isEnabled());
    }
    void anotherLanguageBringsTheTextBack() {
        write("hello");
        QTRY_COMPARE(edit()->toMessageText(), TRANSLATION);
        SettingsManager::instance()->setInputLanguage(PlatformType::Twitch, "alpha", "French");
        QCOMPARE(edit()->toMessageText(), QString("hello"));
        useFakeClaude(app->root(), R"(["bonjour"])");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(edit()->toMessageText(), QString("bonjour"));
    }
    void whatHasNoTextIsSentAtOnce() {
        ChannelStore::instance()->channel({PlatformType::Twitch, "alpha"})->language.clear();  // Doesn't need it
        write("@bob :)");
        QTRY_COMPARE(sent(), QStringList({"@bob :)"}));
        QCOMPARE(edit()->toMessageText(), QString());
    }
    void theOriginalCanBeSentAndErrorsSendNothing() {
        useFakeClaude(app->root(), "[]");
        write("hello");
        QTRY_VERIFY(status().startsWith("Can't translate"));
        QCOMPARE(sent(), QStringList());
        QCOMPARE(edit()->toMessageText(), QString("hello"));
        picture("error");
        QTest::keyClick(edit(), Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(sent(), QStringList({"hello"}));
    }
    void withoutTranslationTheInputIsAsBefore() {
        SettingsManager::instance()->setTranslatesInput(PlatformType::Twitch, "alpha", false);
        QVERIFY(!find<QLabel>("inputTranslation"));
        QCOMPARE(find<QPushButton>("chatSend")->text(), QString("Chat"));
        write("hello");
        QTRY_COMPARE(sent(), QStringList({"hello"}));
        picture("off");
    }
};
QTEST_MAIN(TestInputTranslation)
#include "test_input_translation.moc"
