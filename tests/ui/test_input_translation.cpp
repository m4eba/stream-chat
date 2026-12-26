#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "helpers/fake_claude.h"
#include "services/channel_store.h"
#include "translation/input_translator.h"
#include "ui/chat_input.h"
#include "ui/input_translation.h"
#include "ui/language_chip.h"

using Layout = InputTranslationLayout;

class TestInputTranslation : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    int m_account = 0;

    template <typename Widget>
    Widget* find(const QString& name) {
        for (auto* widget : app->window()->findChildren<Widget*>(name)) if (widget->isVisible()) return widget;
        return nullptr;
    }
    EmoteTextEdit* edit() { return find<EmoteTextEdit>("chatMessageInput"); }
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
    void theTranslationIsSent_data() {
        QTest::addColumn<int>("kind");
        for (int kind = 0; kind < Layout::COUNT; ++kind)
            QTest::newRow(qPrintable(Layout::name(Layout::Kind(kind)))) << kind;
    }
    void theTranslationIsSent() {
        QFETCH(int, kind);
        Layout::instance()->setKind(Layout::Kind(kind));
        picture(QString("%1-empty").arg(kind));
        QTest::keyClicks(edit(), "@bob hello everyone");
        const QString translation = "@bob こんにちは、みなさん";
        if (kind == Layout::ReplaceText) {
            QTest::keyClick(edit(), Qt::Key_Return);
            QTRY_COMPARE(edit()->toMessageText(), translation);
            QCOMPARE(sent(), QStringList());
            picture(QString("%1-ready").arg(kind));
            QTest::keyClick(edit(), Qt::Key_Escape);
            QCOMPARE(edit()->toMessageText(), QString("@bob hello everyone"));
            QTest::keyClick(edit(), Qt::Key_Return);
            QTRY_COMPARE(edit()->toMessageText(), translation);
        } else if (kind == Layout::TwoFields) {
            QTRY_COMPARE(find<QLineEdit>("inputTranslationField")->text(), translation);
            picture(QString("%1-ready").arg(kind));
        } else {
            QTRY_VERIFY(find<QLabel>("inputTranslation") && find<QLabel>("inputTranslation")->text() == translation);
            picture(QString("%1-ready").arg(kind));
        }
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({translation}));
        QCOMPARE(edit()->toMessageText(), QString());
    }
    void enterBeforeTheTranslationIsReadySendsItLater() {
        Layout::instance()->setKind(Layout::InTheBox);
        QTest::keyClicks(edit(), "hello");
        QTest::keyClick(edit(), Qt::Key_Return);
        QCOMPARE(sent(), QStringList());
        ChannelStore::instance()->setLiveStatus({PlatformType::Twitch, "alpha"}, true, 6);  // Doesn't stop it
        QTRY_COMPARE(sent(), QStringList({"こんにちは、みなさん"}));

        QTest::keyClicks(edit(), "hello");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTest::keyClick(edit(), Qt::Key_Escape);
        QTRY_COMPARE(find<QLabel>("inputTranslation")->text(), QString("こんにちは、みなさん"));
        QCOMPARE(sent().size(), 1);
    }
    void theSecondFieldCanBeEdited() {
        Layout::instance()->setKind(Layout::TwoFields);
        QTest::keyClicks(edit(), "hello");
        auto* second = find<QLineEdit>("inputTranslationField");
        QTRY_COMPARE(second->text(), QString("こんにちは、みなさん"));
        QTest::keyClicks(second, "!");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({"こんにちは、みなさん!"}));
    }
    void theOriginalCanBeSentAndErrorsSendNothing() {
        Layout::instance()->setKind(Layout::InTheBox);
        useFakeClaude(app->root(), "[]");
        QTest::keyClicks(edit(), "hello");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_VERIFY(find<QLabel>("inputTranslation")->text().startsWith("Can't translate"));
        QCOMPARE(sent(), QStringList());
        QCOMPARE(edit()->toMessageText(), QString("hello"));
        picture("error");
        QTest::keyClick(edit(), Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(sent(), QStringList({"hello"}));
    }
    void withoutTranslationTheInputIsAsBefore() {
        SettingsManager::instance()->setTranslatesInput(PlatformType::Twitch, "alpha", false);
        QCOMPARE(edit()->height(), 40);
        QTest::keyClicks(edit(), "hello");
        QTest::keyClick(edit(), Qt::Key_Return);
        QTRY_COMPARE(sent(), QStringList({"hello"}));
        picture("off");
    }
    void theSwitcherChangesTheLayout() {
        Layout::instance()->setKind(Layout::InTheBox);
        QVERIFY(edit()->height() > 40);
        QTest::mouseClick(find<QPushButton>("nextLayout"), Qt::LeftButton);
        QCOMPARE(Layout::instance()->kind(), Layout::CardAbove);
        QCOMPARE(edit()->height(), 40);
        QTest::mouseClick(find<QPushButton>("previousLayout"), Qt::LeftButton);
        QTest::mouseClick(find<QPushButton>("previousLayout"), Qt::LeftButton);
        QCOMPARE(Layout::instance()->kind(), Layout::TwoFields);
        QVERIFY(find<QLineEdit>("inputTranslationField"));
    }
};
QTEST_MAIN(TestInputTranslation)
#include "test_input_translation.moc"
