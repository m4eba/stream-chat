#include <QtTest>
#include <QCryptographicHash>
#include <QMenu>
#include <QNetworkProxy>
#include "captions/caption_service.h"
#include "core/shared_network.h"
#include "helpers/desktop_test_harness.h"
#include "helpers/fake_claude.h"
#include "helpers/http_test_server.h"
#include "local_models/local_model.h"
#include "translation/translation_client.h"
#include "ui/player/caption_overlay.h"
#include "ui/player/player_cell_widget.h"

class TestCaptions : public QObject {
    Q_OBJECT
    static inline const QDateTime BROADCAST{QDate(2026, 5, 4), QTime(12, 30, 5, 320), Qt::UTC};
    std::unique_ptr<DesktopTestHarness> app;

    static bool shows(CaptionOverlay& overlay, const QColor& color) {
        const QImage image = overlay.grab().toImage();
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixelColor(x, y) == color) return true;
        return false;
    }
    static void installModel(const LocalModel& model) {
        QDir().mkpath(QFileInfo(model.path()).path());
        QFile file(model.path());
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    // As if the player had downloaded the stream from second 100 to 103
    static std::unique_ptr<CaptionStream> playStream() {
        auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        auto* sound = new QTimer(stream.get());
        connect(sound, &QTimer::timeout, stream.get(), [stream = stream.get()] {
            stream->addSound(QByteArray(3 * 2 * 16000, 0), {0, 100}, BROADCAST);  // Until the server is ready for it
        });
        sound->start(20);
        return stream;
    }
    QString streamLog(const QString& language = {}) const {
        QFile file(app->root() + "/log/twitch/alpha/" + BROADCAST.toLocalTime().toString("yyyy-MM-dd") + "-stream" + language
                   + ".txt");
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
private slots:
    void initTestCase() {
        qputenv("STREAMCHAT_WHISPER_SERVER", FAKE_MODEL_SERVER);
        app = std::make_unique<DesktopTestHarness>();
        qputenv("STREAMCHAT_CAPTION_TRACE", (app->root() + "/trace").toUtf8());
        auto* settings = SettingsManager::instance();
        settings->setCaptionColor(Qt::green);
        settings->setCaptionTranslationColor(Qt::blue);
    }
    void cleanup() {
        CaptionService::shutdown();
        qunsetenv("FAKE_MODEL_SERVER_GPU_FAILS");
    }

    void theModeDecidesWhichTextIsShown() {
        SettingsManager::instance()->setSpeechModel("tiny");  // Not installed
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Original);
        overlay.setPlaying(true);
        overlay.addCaption("a", "Hola a todos");
        QVERIFY(shows(overlay, Qt::green));
        QVERIFY(!shows(overlay, Qt::blue));

        overlay.setMode(CaptionMode::Translation);
        overlay.addCaption("b", "Buenos dias");
        overlay.setTranslation("a", "Hello everyone");
        QVERIFY(shows(overlay, Qt::blue));
        QVERIFY(!shows(overlay, Qt::green));  // "b" waits for its translation
        overlay.setTranslation("b", "");
        QVERIFY(shows(overlay, Qt::green));   // and shows the original without one

        overlay.setMode(CaptionMode::Both);
        overlay.setTranslation("b", "Good morning");
        QVERIFY(shows(overlay, Qt::green) && shows(overlay, Qt::blue));
        overlay.setPlaying(false);
        QVERIFY(overlay.isHidden());
    }
    void whatIsStillBeingSaidIsShownFaintlyUntilItIsCertain() {
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Original);
        overlay.previewCaption("a", "Hola a todas", 0);
        QVERIFY(!shows(overlay, Qt::green));
        const QImage uncertain = overlay.grab().toImage();
        overlay.previewCaption("a", "Hola a todos", 6);
        QVERIFY(shows(overlay, Qt::green));
        QVERIFY(overlay.grab().toImage() != uncertain);

        const QImage preview = overlay.grab().toImage();
        overlay.addCaption("a", "Hola a todos");
        const QImage finished = overlay.grab().toImage();
        QVERIFY(finished != preview);
        overlay.previewCaption("b", "Buenos", 0);
        overlay.setMode(CaptionMode::Translation);
        overlay.setTranslation("a", "");
        QCOMPARE(overlay.grab().toImage(), finished);  // Only finished captions are translated
    }
    void theSizeFollowsTheSettings() {
        auto textHeight = [](CaptionSize size) {
            SettingsManager::instance()->setCaptionSize(size);
            CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
            overlay.resize(640, 360);
            overlay.setMode(CaptionMode::Original);
            overlay.addCaption("a", "Hola");
            const QImage image = overlay.grab().toImage();
            int rows = 0;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y) == QColor(Qt::green)) { ++rows; break; }
            return rows;
        };
        const int small = textHeight(CaptionSize::Small);
        QVERIFY(small > 0);
        QVERIFY(textHeight(CaptionSize::Large) > 5 * small / 4);
        SettingsManager::instance()->setCaptionSize(CaptionSize::Normal);
    }
    void captionsStayWhileTheyAreSpokenAndAWhileLonger() {
        auto* settings = SettingsManager::instance();
        QCOMPARE(settings->captionLinger(), 1.0);
        settings->setCaptionLinger(0);
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Original);
        QElapsedTimer time;
        auto shownFor = [&] {
            time.start();
            [&] { QTRY_VERIFY(!shows(overlay, Qt::green)); }();
            return time.elapsed();
        };
        overlay.addCaption("a", "Hola", 2000);
        const qint64 spoken = shownFor();
        QVERIFY2(spoken >= 1900 && spoken < 2600, qPrintable(QString::number(spoken)));
        overlay.addCaption("b", "Hola", 0);  // Late, but long enough to read it
        const qint64 late = shownFor();
        QVERIFY2(late >= 900 && late < 1600, qPrintable(QString::number(late)));
        settings->setCaptionLinger(1);
        overlay.addCaption("c", "Hola", 0);
        QVERIFY(shownFor() >= 1900);

        // The original doesn't wait for a late translation, which is still shown
        settings->setCaptionLinger(0);
        overlay.setMode(CaptionMode::Both);
        overlay.addCaption("d", "Hola", 0);
        QVERIFY(shownFor() < 1600);
        overlay.setTranslation("d", "Hello");
        QVERIFY(shows(overlay, Qt::blue));
        settings->setCaptionLinger(1);
    }
    void newSpeechDoesNotReplaceTranslationsBeforeTheyAreRead() {
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Both);
        auto shown = [&] {
            overlay.grab();
            QFile file(app->root() + "/trace");
            QStringList ids;
            if (!file.open(QIODevice::ReadOnly)) return ids;
            while (!file.atEnd()) {
                const QJsonObject line = QJsonDocument::fromJson(file.readLine()).object();
                if (line["step"] != "shown") continue;
                ids.clear();
                for (const QJsonValue& caption : line["captions"].toArray()) ids.append(caption["id"].toString());
            }
            return ids;
        };
        for (const QString id : {"a", "b", "c"}) overlay.addCaption(id, "Hola");
        QCOMPARE(shown(), QStringList({"b", "c"}));  // Nothing is translated yet
        overlay.setTranslation("a", "Hello");
        QCOMPARE(shown(), QStringList({"a", "b", "c"}));
        overlay.previewCaption("d", "Buenos", 0);
        QCOMPARE(shown(), QStringList({"a", "c", "d"}));  // c has just finished, and stays
        overlay.setTranslation("b", "Hello");
        QCOMPARE(shown(), QStringList({"a", "b", "c", "d"}));
        overlay.setTranslation("c", "Hello");
        QCOMPARE(shown(), QStringList({"b", "c", "d"}));
        QTRY_COMPARE(shown(), QStringList());  // Each only for its time
    }
    void aMissingModelIsExplained() {
        SettingsManager::instance()->setSpeechModel("tiny");
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        QVERIFY(stream->status().contains("speech model isn't downloaded"));
    }
    void speechIsRecognizedTranslatedAndLogged() {
        installModel(LocalModel::speech("base"));
        useFakeClaude(app->root(), R"(["Hello everyone"])");
        auto* settings = SettingsManager::instance();
        settings->setSpeechModel("base");
        settings->setTranscriptLogPath(app->root() + "/log");
        settings->setEnableTranscriptLogging(true);

        const auto stream = playStream();
        const auto sameChannel = playStream();  // Doesn't write the same log
        stream->setTranslated(true);
        QSignalSpy previews(stream.get(), &CaptionStream::captionPreviewed);
        QSignalSpy captions(stream.get(), &CaptionStream::captionAdded);
        QSignalSpy translations(stream.get(), &CaptionStream::captionTranslated);

        // Everything waits until the player reaches the speech, which begins at second 101
        QTRY_COMPARE(streamLog("-english").count('\n'), 1);
        stream->setPosition({0, 100.9});
        QCOMPARE(previews.count() + captions.count() + translations.count(), 0);
        stream->setPosition({0, 101.3});
        QCOMPARE(previews.count(), 1);
        QCOMPARE(captions.count(), 1);
        QCOMPARE(previews[0], QVariantList({captions[0][0], "Hola", 2, -1}));
        QCOMPARE(captions[0][1].toString(), QString("Hola a todos"));
        QCOMPARE(captions[0][2].toInt(), 700);  // Said until second 102
        QCOMPARE(translations.count(), 1);
        QCOMPARE(translations[0], QVariantList({captions[0][0], "Hello everyone"}));
        const QString original = streamLog();
        QCOMPARE(original.count('\n'), 1);
        // It was said 1 s after the sound began
        QCOMPARE(original, BROADCAST.addSecs(1).toLocalTime().toString("[HH:mm:ss.zzz]") + " Hola a todos\n");
        QCOMPARE(streamLog("-english"), QString(original).replace("Hola a todos", "Hello everyone"));
        settings->setEnableTranscriptLogging(false);
    }
    void theTranslationIsLoadedAfterTheSpeechModelBeforeItIsNeeded() {
        installModel(LocalModel::speech("base"));
        useFakeClaude(app->root(), R"(["Hello"])");
        TranslationClient::shutdown();
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        const ModelServer& translation = TranslationClient::instance()->server();
        stream->setTranslated(true);
        QCoreApplication::processEvents();
        QCOMPARE(translation.processId(), 0);
        QTRY_VERIFY(translation.isReady());  // Nobody has said anything
    }
    void eachSpeakerHasACaptionAndALineInTheLog() {
        installModel(LocalModel::speech("base"));
        installModel(LocalModel::speakers());
        useFakeClaude(app->root(), R"(["Hello everyone.", "Thanks."])");
        auto* settings = SettingsManager::instance();
        settings->setSpeakerColors(true);
        settings->setTranslationLanguage("French");
        settings->setTranscriptLogPath(app->root() + "/speakers");
        settings->setEnableTranscriptLogging(true);
        const auto stream = playStream();
        stream->setTranslated(true);
        QSignalSpy captions(stream.get(), &CaptionStream::captionAdded);
        stream->setPosition({0, 101.3});
        QTRY_COMPARE(captions.count(), 1);
        QCOMPARE(captions[0].mid(1), QVariantList({"Hola a todos.", 700, 0}));
        stream->setPosition({0, 102.3});
        QCOMPARE(captions.count(), 2);
        QCOMPARE(captions[1].mid(1), QVariantList({"Gracias.", 700, 1}));

        auto lines = [&](const QString& language) {
            QFile file(app->root() + "/speakers/twitch/alpha/" + BROADCAST.toLocalTime().toString("yyyy-MM-dd")
                       + "-stream" + language + ".txt");
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        auto line = [](int seconds, const QString& text) {
            return BROADCAST.addSecs(seconds).toLocalTime().toString("[HH:mm:ss.zzz] ") + text + '\n';
        };
        QCOMPARE(lines(""), line(1, "Speaker 1: Hola a todos.") + line(2, "Speaker 2: Gracias."));
        QTRY_COMPARE(lines("-french"), line(1, "Speaker 1: Hello everyone.") + line(2, "Speaker 2: Thanks."));
        settings->setEnableTranscriptLogging(false);
        settings->setSpeakerColors(false);
        QFile::remove(LocalModel::speakers().path());
    }
    void eachSpeakerHasAColor() {
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Both);
        const QColor second("#5ac8fa");
        overlay.addCaption("a", "Hola", 0, 0);
        overlay.setTranslation("a", "Hello");
        QVERIFY(shows(overlay, Qt::green) && !shows(overlay, Qt::blue) && !shows(overlay, second));
        overlay.addCaption("b", "Gracias", 0, 1);
        QVERIFY(shows(overlay, second));

        auto* settings = SettingsManager::instance();
        settings->setCaptionColor(second);  // Then the others get another one
        QVERIFY(shows(overlay, second) && shows(overlay, QColor("#ff9f43")));
        settings->setCaptionColor(Qt::green);
    }
    void theTraceTellsWhatWasShown() {
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Both);
        overlay.setPosition({0, 12.5});
        overlay.addCaption("traced", "Hola", 0, 1);
        overlay.setTranslation("traced", "Hello");
        overlay.grab();
        overlay.grab();  // Nothing new

        QFile file(app->root() + "/trace");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QList<QJsonObject> lines;
        while (!file.atEnd()) {
            const QJsonObject line = QJsonDocument::fromJson(file.readLine()).object();
            if (line["captions"][0]["id"] == "traced") lines.append(line);
        }
        QCOMPARE(lines.size(), 1);
        QCOMPARE(lines[0]["step"].toString(), QString("shown"));
        QCOMPARE(lines[0]["position"].toDouble(), 12.5);
        QCOMPARE(lines[0]["captions"][0]["lines"].toArray(), QJsonArray({"Hola", "Hello"}));
    }
    void captionsOfAPartThatIsLeftOutAreDropped() {
        installModel(LocalModel::speech("base"));
        const auto stream = playStream();
        QSignalSpy captions(stream.get(), &CaptionStream::captionAdded);
        stream->setPosition({0, 99});
        const auto late = playStream();
        late->setPosition({0, 103});
        QSignalSpy lateCaptions(late.get(), &CaptionStream::captionAdded);
        QTRY_COMPARE(lateCaptions.count(), 1);  // Shown at once, the other one was sent before it
        stream->setPosition({1, 5});
        stream->setPosition({1, 200});
        QCOMPARE(captions.count(), 0);
    }
    void speechInTheTargetLanguageIsNotTranslated() {
        installModel(LocalModel::speech("base"));
        useFakeClaude(app->root(), R"(["must not be used"])");
        auto* settings = SettingsManager::instance();
        settings->setTranslationLanguage("Spanish");
        settings->setTranscriptLogPath(app->root() + "/log");
        settings->setEnableTranscriptLogging(true);
        const auto stream = playStream();
        stream->setTranslated(true);
        stream->setPosition({0, 103});
        QSignalSpy translations(stream.get(), &CaptionStream::captionTranslated);
        QTRY_COMPARE(translations.count(), 1);
        QCOMPARE(translations[0][1].toString(), QString());
        settings->setEnableTranscriptLogging(false);
        QCOMPARE(streamLog("-spanish").count('\n'), 1);
        QVERIFY(streamLog("-spanish").endsWith("] Hola a todos\n"));
    }
    void theTranslationServiceCanFindTheSame() {
        installModel(LocalModel::speech("base"));
        useFakeClaude(app->root(), R"(["Hola a todos"])");
        auto* settings = SettingsManager::instance();
        settings->setTranslationLanguage("Catalan");
        settings->setTranscriptLogPath(app->root() + "/log");
        settings->setEnableTranscriptLogging(true);
        const auto stream = playStream();
        stream->setTranslated(true);
        QTRY_COMPARE(streamLog("-catalan").count('\n'), 1);
        settings->setEnableTranscriptLogging(false);
        QVERIFY(streamLog("-catalan").endsWith("] Hola a todos\n"));
    }
    void whisperCanTranslateToEnglishItself() {
        installModel(LocalModel::speech("base"));
        installModel(LocalModel::speech("turbo"));
        auto* settings = SettingsManager::instance();
        settings->setTranslationBackend(TranslationBackend::Whisper);
        settings->setTranslationLanguage("German");  // It can't do that
        settings->setTranscriptLogPath(app->root() + "/whisper");
        settings->setEnableTranscriptLogging(true);
        TranslationClient::shutdown();
        {
            const auto stream = playStream();
            stream->setTranslated(true);
            stream->setPosition({0, 103});
            QSignalSpy translations(stream.get(), &CaptionStream::captionTranslated);
            QTRY_COMPARE(translations.count(), 1);
            QCOMPARE(translations[0][1].toString(), QString("es from 1000 to 2000"));
            QCOMPARE(TranslationClient::instance()->server().processId(), 0);
            QCOMPARE(stream->status(), QString());
        }
        QFile log(app->root() + "/whisper/twitch/alpha/" + BROADCAST.toLocalTime().toString("yyyy-MM-dd")
                  + "-stream-english.txt");
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(log.readAll().endsWith("] es from 1000 to 2000\n"));
        settings->setEnableTranscriptLogging(false);

        settings->setSpeechModel("turbo");
        const auto stream = playStream();
        stream->setTranslated(true);
        stream->setPosition({0, 103});
        QSignalSpy translations(stream.get(), &CaptionStream::captionTranslated);
        QTRY_COMPARE(translations.count(), 1);
        QCOMPARE(translations[0][1].toString(), QString());
        QVERIFY(stream->status().startsWith("Whisper Large Turbo can't translate"));
        settings->setSpeechModel("base");
        QVERIFY(!stream->status().contains("can't translate"));
        settings->setTranslationBackend(TranslationBackend::ClaudeCodeCli);
    }
    void itContinuesOnTheCpuIfTheGpuFails() {
        qputenv("FAKE_MODEL_SERVER_GPU_FAILS", "1");
        installModel(LocalModel::speech("base"));
        const auto stream = playStream();
        stream->setPosition({0, 103});
        QSignalSpy captions(stream.get(), &CaptionStream::captionAdded);
        QTRY_COMPARE(captions.count(), 1);
    }
    void modelsAreCheckedAfterTheDownload() {
        HttpTestServer server;
        server.responseBody = "a model";
        const LocalModel model{"test", "", "whisper", server.url().toString() + '/', "test.bin", 7,
                               QCryptographicHash::hash("a model", QCryptographicHash::Sha256).toHex()};
        ModelDownload download;
        QSignalSpy finished(&download, &ModelDownload::finished);
        sharedNetworkManager()->setProxy(QNetworkProxy::NoProxy);
        download.start(model);
        QVERIFY(download.running());
        QCOMPARE(download.running()->name, QString("test"));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.takeFirst()[0].toString(), QString());
        QVERIFY(model.isInstalled());

        QFile::remove(model.path());
        server.responseBody = "damaged";
        download.start(model);
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(finished[0][0].toString().contains("damaged"));
        QVERIFY(!model.isInstalled());
    }
    void thePlayersMenuChangesItsMode() {
        PlayerCellWidget cell(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        cell.resize(640, 360);
        auto* overlay = cell.findChild<CaptionOverlay*>("captionOverlay");
        auto* button = cell.findChild<QPushButton*>("captionButton");
        QVERIFY(overlay && button);
        QCOMPARE(overlay->mode(), CaptionMode::Off);
        installModel(LocalModel::speech("base"));
        useFakeClaude(app->root(), "[]");
        emit button->menu()->aboutToShow();
        button->menu()->actions().at(2)->trigger();
        QCOMPARE(overlay->mode(), CaptionMode::Translation);
        QVERIFY(button->menu()->actions().at(2)->isChecked());
        QVERIFY(!button->menu()->actions().at(0)->isChecked());
    }
    void thePlayersMenusChooseTheDetectionAndLanguagesOfAChannel() {
        auto* settings = SettingsManager::instance();
        settings->setSpeechModel("base");
        PlayerCellWidget cell(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        cell.resize(640, 360);
        cell.show();
        auto* captionMenu = cell.findChild<QPushButton*>("captionButton")->menu();
        cell.findChild<QPushButton*>("playerSettings")->click();
        auto* settingsMenu = cell.findChild<QMenu*>("playerSettingsMenu");
        QVERIFY(settingsMenu);
        for (QMenu* menu : {captionMenu, settingsMenu}) {
            auto* detection = menu->findChild<QMenu*>("speechDetection");
            auto* languages = menu->findChild<QMenu*>("speechLanguages");
            QVERIFY(detection && languages && menu->toolTipsVisible());
            emit menu->aboutToShow();
            QCOMPARE(detection->title(), QString("Speech detection: Automatic"));
            QCOMPARE(languages->title(), QString("Spoken: Detect automatically"));

            detection->actions().at(2)->trigger();
            QCOMPARE(settings->speechDetection(PlatformType::Twitch, "Alpha"), SpeechDetectionMode::Off);
            QCOMPARE(settings->speechDetection(PlatformType::Kick, "alpha"), SpeechDetectionMode::Automatic);
            emit menu->aboutToShow();
            QCOMPARE(detection->title(), QString("Speech detection: Off"));
            QVERIFY(detection->actions().at(2)->isChecked() && !detection->actions().at(0)->isChecked());
            detection->actions().at(0)->trigger();

            const auto choose = [languages](const QString& code) {
                for (QAction* action : languages->actions())
                    if (action->data() == code) return action->trigger();
                QFAIL("No such language");
            };
            emit languages->aboutToShow();
            choose("ja");
            choose("en");
            QCOMPARE(settings->speechLanguage(PlatformType::Twitch, "alpha"), QString("ja,en"));
            QCOMPARE(settings->speechLanguage(), QString("auto"));
            choose("ko");
            choose("de");  // Not more than three
            QCOMPARE(settings->speechLanguage(PlatformType::Twitch, "alpha"), QString("ja,en,ko"));
            choose("ko");
            emit menu->aboutToShow();
            QCOMPARE(languages->title(), QString("Spoken: Japanese, English"));
            choose("auto");
            QCOMPARE(settings->speechLanguage(PlatformType::Twitch, "alpha"), QString("auto"));
        }
        settingsMenu->close();
    }
    void severalLanguagesCanBeChosenAtOnce() {
        auto* settings = SettingsManager::instance();
        PlayerCellWidget cell(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        auto* languages = cell.findChild<QPushButton*>("captionButton")->menu()->findChild<QMenu*>("speechLanguages");
        languages->popup({0, 0});
        QVERIFY(QTest::qWaitForWindowExposed(languages));
        for (const int index : {2, 3})
            QTest::mouseClick(languages, Qt::LeftButton, {}, languages->actionGeometry(languages->actions().at(index)).center());
        QVERIFY(languages->isVisible());
        QCOMPARE(settings->speechLanguage(PlatformType::Twitch, "alpha").split(',').size(), 2);
        languages->close();
        settings->setSpeechLanguage(PlatformType::Twitch, "alpha", "auto");
    }
    void channelsWhereSpeechIsMissedAreRemembered() {
        installModel(LocalModel::speech("base"));
        auto* settings = SettingsManager::instance();
        settings->setSpeechModel("base");
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        QTRY_VERIFY(CaptionService::instance()->server().isReady());
        QVERIFY(!settings->missesSpeech(PlatformType::Twitch, "alpha"));
        settings->setSpeechLanguage(PlatformType::Twitch, "alpha", "ja,en");  // While it plays
        QTRY_VERIFY(settings->missesSpeech(PlatformType::Twitch, "alpha"));
        const auto next = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        QTRY_VERIFY(!settings->missesSpeech(PlatformType::Twitch, "alpha"));  // The server was told what is remembered
        settings->setSpeechLanguage(PlatformType::Twitch, "alpha", "auto");
    }
    void thePlayersMenuOnlyOffersWhatIsSetUp() {
        auto* settings = SettingsManager::instance();
        PlayerCellWidget cell(Channel("alpha", "alpha", "alpha", PlatformType::Twitch), PlatformType::Twitch, nullptr);
        QMenu* menu = cell.findChild<QPushButton*>("captionButton")->menu();
        const auto enabled = [menu] {
            emit menu->aboutToShow();
            QList<bool> result;
            for (const QAction* action : menu->actions())
                if (action->data().isValid()) result.append(action->isEnabled());
            return result;
        };
        const QList<bool> all{true, true, true, true};
        const QList<bool> onlyTranscribed{true, true, false, false};
        useFakeClaude(app->root(), "[]");
        installModel(LocalModel::speech("base"));
        installModel(LocalModel::speech("turbo"));
        settings->setSpeechModel("base");
        QCOMPARE(enabled(), all);

        settings->setSpeechModel("small");  // Not installed
        QCOMPARE(enabled(), QList<bool>({true, false, false, false}));
        QVERIFY(menu->actions().at(1)->toolTip().contains("isn't downloaded. Download it"));

        settings->setSpeechModel("turbo");
        QCOMPARE(enabled(), all);
        settings->setTranslationBackend(TranslationBackend::Whisper);
        QCOMPARE(enabled(), onlyTranscribed);
        QVERIFY(menu->actions().at(2)->toolTip().contains("Whisper Large Turbo can't translate"));
        settings->setSpeechModel("base");
        QCOMPARE(enabled(), all);

        QFile::remove(LocalModel::translation().path());
        settings->setTranslationBackend(TranslationBackend::Local);
        QCOMPARE(enabled(), onlyTranscribed);
        installModel(LocalModel::translation());
        QCOMPARE(enabled(), all);
        settings->setTranslationBackend(TranslationBackend::ClaudeCodeCli);
    }

    void theBackgroundsOpacityLeavesTheTextAsItIs() {
        auto* settings = SettingsManager::instance();
        settings->setCaptionBackground(Qt::red);
        CaptionOverlay overlay(PlatformType::Twitch, "alpha", true, nullptr);
        overlay.resize(640, 360);
        overlay.setMode(CaptionMode::Original);
        overlay.addCaption("a", "Hola a todos");
        QVERIFY(shows(overlay, Qt::red));
        settings->setCaptionOpacity(40);
        QCOMPARE(settings->captionOpacity(), 40);
        QCOMPARE(settings->captionBackground().rgb(), QColor(Qt::red).rgb());
        QVERIFY(!shows(overlay, Qt::red));
        QVERIFY(shows(overlay, Qt::green));
    }
};

QTEST_MAIN(TestCaptions)
#include "test_captions.moc"
