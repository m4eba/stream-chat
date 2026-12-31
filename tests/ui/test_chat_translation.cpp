#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include "helpers/desktop_test_harness.h"
#include "helpers/fake_claude.h"
#include "services/chat_connection_manager.h"
#include "services/live_filters.h"
#include "translation/chat_translator.h"
#include "ui/settings_dialog.h"

class TestChatTranslation : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;

    QPushButton* translateButton() {
        for (auto* button : app->window()->findChildren<QPushButton*>("paneTranslate"))
            if (button->isVisible()) return button;
        return nullptr;
    }
    static QStringList translations() {
        QStringList result;
        auto* connections = ChatConnectionManager::instance();
        for (const auto& key : connections->allConnectionKeys())
            for (const auto& message : connections->messages(key)) result.append(message.translation());
        return result;
    }
    static int messageCount() { return translations().size(); }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() {
        SettingsManager::instance()->setTranslatesChat(PlatformType::Twitch, "alpha", false);
        app->clear();
    }
    void turningItOnTranslatesRecentMessages() {
        useFakeClaude(app->root(), R"(["Hello everyone"])");
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        app->publish("alpha", "Hola a todos");
        app->publish("alpha", "123");  // Nothing to translate
        QTRY_COMPARE(messageCount(), 2);
        QTest::qWait(50);
        auto* button = translateButton();
        QVERIFY(button && !button->isChecked());

        QSignalSpy translated(ChatTranslator::instance(), &ChatTranslator::messageTranslated);
        QTest::mouseClick(button, Qt::LeftButton);
        QVERIFY(SettingsManager::instance()->translatesChat(PlatformType::Twitch, "alpha"));
        QTRY_COMPARE(translated.count(), 1);
        QCOMPARE(translations(), QStringList({"Hello everyone", ""}));

        app->publish("alpha", "Hola otra vez");
        QTRY_COMPARE(translated.count(), 2);
    }
    void repeatedTextsAreTranslatedOnce() {
        useFakeClaude(app->root(), R"(["lol"])");  // One translation, a second text would be an error
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        SettingsManager::instance()->setTranslatesChat(PlatformType::Twitch, "alpha", true);
        app->publish("alpha", "jajaaaaa");
        app->publish("alpha", "jajaaaaaaaaa");
        QTRY_COMPARE(translations(), QStringList({"lol", "lol"}));

        QFile program(app->root() + "/bin/claude");
        QVERIFY(program.open(QIODevice::WriteOnly));
        program.write("#!/bin/sh\nexit 1\n");
        program.close();
        QSignalSpy translated(ChatTranslator::instance(), &ChatTranslator::messageTranslated);
        app->publish("alpha", "jajaaaa");
        QTRY_COMPARE(translated.count(), 1);
        QCOMPARE(translations(), QStringList({"lol", "lol", "lol"}));
    }
    void repeatedTextsUseTheLanguageOfTheirTime() {
        useFakeClaude(app->root(), "[]");
        QFile program(app->root() + "/bin/claude");
        QVERIFY(program.open(QIODevice::WriteOnly));
        const QString started = app->root() + "/started", released = app->root() + "/released";
        program.write(QString("#!/bin/sh\ncat > /dev/null\ntext=Hallo\n"
                              "case \"$*\" in *'into English'*) text=Hello; touch '%1'\n"
                              "while [ ! -e '%2' ]; do sleep 0.05; done;; esac\n"
                              "echo '{\"is_error\": false, \"structured_output\": {\"translations\": [\"'$text'\"]}}'\n")
                          .arg(started, released).toUtf8());
        program.close();
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        SettingsManager::instance()->setTranslatesChat(PlatformType::Twitch, "alpha", true);
        app->publish("alpha", "Hola");
        QTRY_VERIFY(QFile::exists(started));
        SettingsManager::instance()->setTranslationLanguage("German");
        app->publish("alpha", "Hola");
        QTRY_COMPARE(messageCount(), 2);
        QTest::qWait(50);
        QFile release(released);
        QVERIFY(release.open(QIODevice::WriteOnly));
        QTRY_COMPARE(translations(), QStringList({"Hello", "Hallo"}));
    }
    void filtersFindTranslations() {
        useFakeClaude(app->root(), R"(["Hello everyone"])");
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        SettingsManager::instance()->setTranslatesChat(PlatformType::Twitch, "alpha", true);
        const auto byTranslation = LiveFilters::instance()->get("everyone");
        const auto byText = LiveFilters::instance()->get("hola");
        QSignalSpy translated(byText.get(), &LiveFilter::translated);
        app->publish("alpha", "Hola a todos");
        QTRY_COMPARE(byText->matches().size(), 1);
        QVERIFY(byTranslation->matches().isEmpty());
        QTRY_COMPARE(byTranslation->matches().size(), 1);
        QCOMPARE(byTranslation->matches().first().message.rawContent(), QString("Hola a todos"));
        QCOMPARE(translated.count(), 1);
        QCOMPARE(byText->matches().first().message.translation(), QString("Hello everyone"));
        QCOMPARE(LiveFilters::instance()->get("todos everyone")->matches().size(), 0);
    }
    void messagesFromTheLogAreNotTranslated() {
        useFakeClaude(app->root(), R"(["Hello everyone"])");
        const QString folder = app->root() + "/logs";
        const QString day = folder + "/twitch/alpha/" + QDate::currentDate().toString("yyyy-MM-dd");
        QVERIFY(QDir().mkpath(folder + "/twitch/alpha"));
        for (const QString& name : {day + ".txt", day + "-english.txt", day + "-de.txt"}) {  // The others have translations
            QFile file(name);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[00:00:01] Viewer: Hola de antes\n");
        }
        auto* settings = SettingsManager::instance();
        settings->setChatLogPath(folder);
        settings->setEnableChatLogging(true);
        app->open("alpha");
        QTRY_COMPARE(messageCount(), 1);
        QTRY_VERIFY(app->connected("alpha"));
        app->publish("alpha", "Hola a todos");
        QTRY_COMPARE(messageCount(), 2);
        QTest::mouseClick(translateButton(), Qt::LeftButton);
        QTRY_COMPARE(translations(), QStringList({"", "Hello everyone"}));
        QFile log(day + "-english.txt");
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(log.readAll().endsWith(": Hello everyone\n"));
        settings->setEnableChatLogging(false);
    }
    void errorsAreShownAtTheButton() {
        useFakeClaude(app->root(), "[]");
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        QTRY_VERIFY(translateButton());
        QTest::mouseClick(translateButton(), Qt::LeftButton);
        app->publish("alpha", "Hola a todos");
        QTRY_VERIFY(translateButton()->toolTip().contains("incomplete"));
    }
    void whisperCannotTranslateChats() {
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::Whisper);
        app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        QTRY_VERIFY(translateButton());
        QVERIFY(!translateButton()->isEnabled());
        QVERIFY(translateButton()->toolTip().contains("Choose another service"));
    }
    void theButtonIsDisabledWithoutAKeyButCanBeTurnedOff() {
        qunsetenv("OPENAI_API_KEY");
        auto* settings = SettingsManager::instance();
        settings->setTranslationBackend(TranslationBackend::OpenAiApi);
        app->open("alpha");
        QTRY_VERIFY(translateButton());
        QVERIFY(!translateButton()->isEnabled());
        QVERIFY(translateButton()->toolTip().contains("API key"));
        settings->setTranslationApiKey(TranslationBackend::OpenAiApi, "key");
        QVERIFY(translateButton()->isEnabled());

        settings->setTranslatesChat(PlatformType::Twitch, "alpha", true);
        settings->setTranslationApiKey(TranslationBackend::OpenAiApi, {});
        QVERIFY(translateButton()->isEnabled());
        QTest::mouseClick(translateButton(), Qt::LeftButton);
        QVERIFY(!settings->translatesChat(PlatformType::Twitch, "alpha"));
        QVERIFY(!translateButton()->isEnabled());
    }
    void theButtonNoticesWhatNobodyTellsItWhenHovered() {
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::OpenAiApi);
        app->open("alpha");
        QTRY_VERIFY(translateButton());
        QVERIFY(!translateButton()->isEnabled());
        qputenv("OPENAI_API_KEY", "key");  // Like a program that was installed
        QEnterEvent event({1, 1}, {1, 1}, {1, 1});
        QCoreApplication::sendEvent(translateButton(), &event);
        qunsetenv("OPENAI_API_KEY");
        QVERIFY(translateButton()->isEnabled());
    }
    void theSettingsKeepAModelAndKeyForEachService() {
        auto* settings = SettingsManager::instance();
        {
            SettingsDialog dialog;
            auto* backend = dialog.findChild<QComboBox*>("translationBackend");
            auto* model = dialog.findChild<QComboBox*>("translationModel");
            auto* key = dialog.findChild<QLineEdit*>("translationKey");
            QVERIFY(backend && model && key);
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::OpenAiApi)));
            key->setText("openai-key");
            model->setCurrentText("own-model");
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::ClaudeApi)));
            QVERIFY(key->text().isEmpty());
            key->setText("claude-key");
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::Local)));
            auto* download = dialog.findChild<QWidget*>("translationModelDownload");
            QVERIFY(!download->isHidden() && key->isHidden() && model->isHidden());
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::Whisper)));
            auto* language = dialog.findChild<QWidget*>("translationLanguage");
            QVERIFY(download->isHidden() && key->isHidden() && model->isHidden() && language->isHidden());
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::ClaudeApi)));
            QVERIFY(!language->isHidden());
            QVERIFY(download->isHidden() && !key->isHidden() && !model->isHidden());
            dialog.findChild<QComboBox*>("speechStreaming")->setCurrentIndex(1);
            dialog.findChild<QComboBox*>("captionSize")->setCurrentIndex(2);
            dialog.findChild<QDoubleSpinBox*>("captionLinger")->setValue(2.5);
            dialog.findChild<QSlider*>("captionOpacity")->setValue(30);
            dialog.findChild<QComboBox*>("speechLanguage")->setCurrentIndex(0);
            dialog.findChild<QComboBox*>("speechDetection")->setCurrentIndex(2);
            DesktopTestHarness::button(&dialog, "Apply")->click();
        }
        QCOMPARE(settings->translationBackend(), TranslationBackend::ClaudeApi);
        QCOMPARE(settings->translationApiKey(TranslationBackend::ClaudeApi), QString("claude-key"));
        QCOMPARE(settings->translationApiKey(TranslationBackend::OpenAiApi), QString("openai-key"));
        QCOMPARE(settings->translationModel(TranslationBackend::OpenAiApi), QString("own-model"));
        QCOMPARE(settings->captionSize(), CaptionSize::Large);
        QCOMPARE(settings->captionLinger(), 2.5);
        QCOMPARE(settings->captionOpacity(), 30);
        QCOMPARE(settings->speechLanguage(), QString("auto"));
        QCOMPARE(settings->speechDetection(), SpeechDetectionMode::Off);
        QCOMPARE(settings->speechDetection(PlatformType::Twitch, "alpha"), SpeechDetectionMode::Off);
        QVERIFY(!settings->speechStreaming());
    }
    void theSettingsOfferNewModels() {
        const QString program = app->root() + "/bin/codex";
        QVERIFY(QDir().mkpath(app->root() + "/bin"));
        QFile file(program);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\n[ \"$*\" = 'debug models' ] && echo '{\"models\": ["
                   "{\"slug\": \"gpt-8-sol\", \"visibility\": \"list\"}, "
                   "{\"slug\": \"gpt-9-sol\", \"visibility\": \"hide\"}, "
                   "{\"slug\": \"gpt-8-luna\", \"visibility\": \"list\"}]}'\n");
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        file.close();
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", (app->root() + "/bin:").toUtf8() + path);
        {
            SettingsDialog dialog;
            auto* backend = dialog.findChild<QComboBox*>("translationBackend");
            auto* model = dialog.findChild<QComboBox*>("translationModel");
            backend->setCurrentIndex(backend->findData(static_cast<int>(TranslationBackend::CodexCli)));
            model->setCurrentText("my-choice");
            QTRY_VERIFY(model->findText("gpt-8-sol") >= 0);
            QCOMPARE(model->count(), 2);
            QCOMPARE(model->currentText(), QString("my-choice"));
        }
        qputenv("PATH", path);
    }
    void aLanguageThatIsNotInTheListStaysUntilAnotherIsChosen() {
        auto* settings = SettingsManager::instance();
        settings->setTranslationLanguage("german");
        QCOMPARE(SettingsDialog().findChild<QComboBox*>("translationLanguage")->currentText(), QString("German"));
        settings->setTranslationLanguage("Catalan");
        SettingsDialog dialog;
        auto* language = dialog.findChild<QComboBox*>("translationLanguage");
        QVERIFY(!language->isEditable());
        QCOMPARE(language->currentText(), QString("Catalan"));
        DesktopTestHarness::button(&dialog, "Apply")->click();
        QCOMPARE(settings->translationLanguage(), QString("Catalan"));
        language->setCurrentText("Japanese");
        DesktopTestHarness::button(&dialog, "Apply")->click();
        QCOMPARE(settings->translationLanguage(), QString("Japanese"));
    }
};

QTEST_MAIN(TestChatTranslation)
#include "test_chat_translation.moc"
