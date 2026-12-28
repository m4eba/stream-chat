#include <QtTest>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include "captions/caption_service.h"
#include "helpers/desktop_test_harness.h"
#include "local_models/local_model.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/window_manager.h"
#include "translation/translation_client.h"
#include "ui/chat_window.h"
#include "ui/settings_dialog.h"
#include "ui/views/model_status_view.h"

class TestModelStatus : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    const ViewKey STATUS{ModelStatusView::TYPE, {}, {}};

    static void installModel(const LocalModel& model) {
        QDir().mkpath(QFileInfo(model.path()).path());
        QFile file(model.path());
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    int openPage() {
        ChatTabManager::instance()->openView(STATUS);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return ChatTabManager::instance()->activeTabId();
    }
    ModelStatusView* page() { return app->tabs()->findChild<ModelStatusView*>(); }
    // Of the card "detection", "speech" or "translation"
    QString text(const QString& card, const QString& name) {
        for (auto* frame : page()->findChildren<QFrame*>("modelStatusCard"))
            if (frame->accessibleName() == card) return frame->findChild<QLabel*>(name)->text();
        return {};
    }
private slots:
    void initTestCase() {
        qputenv("STREAMCHAT_WHISPER_SERVER", FAKE_MODEL_SERVER);
        qputenv("STREAMCHAT_TRANSLATION_SERVER", FAKE_MODEL_SERVER);
        app = std::make_unique<DesktopTestHarness>();
    }
    void cleanup() {
        app->clear();
        CaptionService::shutdown();
        TranslationClient::shutdown();
    }

    void itIsATabButNotAChannel() {
        auto* manager = ChatTabManager::instance();
        const int chat = app->open("alpha");
        QTRY_VERIFY(app->connected("alpha"));
        app->httpRequests.clear();

        const int tab = openPage();
        QVERIFY(tab != chat);
        QVERIFY(page() && page()->isVisible());
        QCOMPARE(app->tabs()->tabBar()->tabName(tab), "Model Status");
        manager->setActiveTab(chat);
        QCOMPARE(openPage(), tab);  // Not a second one
        QCOMPARE(manager->tabCount(), 2);

        QCOMPARE(ChannelStore::instance()->channels().size(), 1);
        QCOMPARE(ChatConnectionManager::instance()->allConnectionKeys().size(), 1);
        QTest::qWait(100);
        QVERIFY(app->httpRequests.filter("model-status").isEmpty());

        // The sidebar couldn't show it again, so it isn't hidden like a chat
        emit app->tabs()->tabCloseRequested(tab);
        QVERIFY(!manager->tab(tab));
        openPage();
        QVERIFY(page());
    }
    void theSettingsOpenIt() {
        SettingsDialog dialog(app->window());
        dialog.show();
        QVERIFY(!page());
        dialog.findChild<QPushButton*>("openModelStatus")->click();
        QVERIFY(page());
        QVERIFY(dialog.isVisible());  // Unsaved settings stay
    }
    void itCanBeNextToAChat() {
        auto* manager = ChatTabManager::instance();
        const int tab = openPage();
        const int chat = app->open("alpha");
        manager->setActiveTab(chat);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(50);

        auto* handle = DesktopTestHarness::tabHandle(app->tabs()->tabBar(), tab);
        auto* pane = app->tabs()->splitContainer()->findChild<SplitPane*>();
        QVERIFY(DesktopTestHarness::drag(handle, handle->rect().center(), pane, {15, pane->height() / 2}));
        QTRY_COMPARE(manager->tabCount(), 1);
        const SplitTree& tree = manager->tab(chat)->splitTree;
        QCOMPARE(tree.allLeaves().size(), 2);
        QCOMPARE(tree.views().first(), STATUS);
        QVERIFY(page());
        QCOMPARE(app->tabs()->tabBar()->tabName(chat), "Model Status, alpha");

        const SplitTree restored = SplitTree::fromJson(tree.toJson());
        QCOMPARE(restored.views(), tree.views());
    }
    void itCanBeInAnotherWindow() {
        auto* window = WindowManager::instance()->createWindow();
        window->openView(STATUS, {});
        window->show();
        QVERIFY(window->findChild<ModelStatusView*>());
    }
    void itShowsHowBothModelsAreDoing() {
        SettingsManager::instance()->setSpeechModel("base");
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::OpenAiApi);
        openPage();
        QVERIFY(text("speech", "state").contains("Not running"));
        QVERIFY(text("speech", "model").startsWith("Whisper Base"));
        QVERIFY(text("translation", "model").startsWith("gpt-"));  // Also services on the internet

        installModel(LocalModel::speech("base"));
        installModel(LocalModel::translation());
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::Local);
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        stream->setTranslated(true);
        QTimer sound;
        connect(&sound, &QTimer::timeout, this, [&] { stream->addSound(QByteArray(3 * 2 * 16000, 0), {0, 100}, QDateTime::currentDateTime()); });
        sound.start(20);

        for (const QString card : {"speech", "translation"}) {
            QTRY_VERIFY(text(card, "state").contains("Ready"));
            QTRY_VERIFY(text(card, "delay").endsWith(" s"));
            QVERIFY(text(card, "model").endsWith(" · fake"));
            QVERIFY(text(card, "problem").contains("Only 75 %"));
            QTRY_COMPARE(text(card, "processGpuMemory"), "1024 MB");
            QCOMPARE(text(card, "ram"), "300 MB");
            QVERIFY(text(card, "cpu").endsWith(" %"));
            QVERIFY(text(card, "process").toLongLong() > 0);
            QVERIFY(text(card, "running").endsWith(" s"));
            QCOMPARE(text(card, "crashes"), "0");
        }
        QCOMPARE(text("translation", "results"), "1");
        QVERIFY(text("speech", "firstWords").endsWith(" s"));
        QTRY_COMPARE(text("speech", "speed"), "40× real time");  // 1 s of audio in 25 ms
        QCOMPARE(text("translation", "speed"), "40000 tokens/s");
        QCOMPARE(page()->findChild<QLabel*>("gpuMemory")->text(),
                 "GPU memory: 2.0 of 4.0 GB used, by all programs together");
        QVERIFY(page()->findChild<QLabel*>("punctuality")->text().contains("1 of 1 translated captions"));
    }
    void itShowsTheSpeechDetectionOfEachStream() {
        auto* settings = SettingsManager::instance();
        settings->setSpeechModel("base");
        installModel(LocalModel::speech("base"));
        openPage();
        QVERIFY(text("detection", "state").contains("Not running"));

        const QByteArray sound(3 * 2 * 16000, 0);
        const auto alpha = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        auto beta = CaptionService::instance()->createStream(PlatformType::Kick, "beta");
        const auto rows = [this] { return page()->findChildren<QWidget*>("detectionStream"); };
        const auto textIn = [&](int row, const QString& name) { return rows().at(row)->findChild<QLabel*>(name)->text(); };
        QTRY_COMPARE(rows().size(), 2);
        QCOMPARE(textIn(0, "speechHeard"), QString::fromUtf8("–"));
        QVERIFY(textIn(0, "detectionState").contains("Automatic, now on. Whisper only gets"));
        alpha->addSound(sound, {0, 100}, QDateTime::currentDateTime());
        QTRY_COMPARE(textIn(0, "speechHeard"), "7 %");
        QCOMPARE(textIn(0, "understood"), "3 of 12");
        QVERIFY(textIn(0, "detectionState").contains("hears almost nobody"));
        QCOMPARE(textIn(1, "speechHeard"), QString::fromUtf8("–"));

        // The same menu as in the player
        rows().at(0)->findChild<QMenu*>("speechDetection")->actions().at(2)->trigger();
        QCOMPARE(settings->speechDetection(PlatformType::Twitch, "alpha"), SpeechDetectionMode::Off);
        QTRY_VERIFY(textIn(0, "detectionState").contains("Off."));
        QVERIFY(textIn(1, "detectionState").contains("Automatic"));
        settings->setSpeechLanguage(PlatformType::Kick, "beta", "ja,en");  // The fake server misses its speech
        QTRY_VERIFY(textIn(1, "detectionState").contains("Automatic, now off"));

        beta.reset();
        QTRY_COMPARE(rows().size(), 1);
        settings->setSpeechModel("nemotron");
        QTRY_VERIFY(text("detection", "state").contains("Not used"));
        QTRY_VERIFY(rows().isEmpty());
    }
    void itFitsIntoAnyWidth() {
        SettingsManager::instance()->setSpeechModel("base");
        installModel(LocalModel::speech("base"));
        ModelStatusView view;
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        view.resize(1200, 700);
        view.show();
        QTRY_VERIFY(view.findChild<QWidget*>("detectionStream"));
        const auto top = [&](const QString& name) {
            auto* label = view.findChild<QLabel*>(name);
            return label->mapTo(&view, QPoint()).y();
        };
        auto* bar = view.findChild<QScrollArea*>()->horizontalScrollBar();
        const auto cards = view.findChildren<QFrame*>("modelStatusCard");
        QCOMPARE(cards.size(), 3);
        for (const int width : {1200, 860, 700, 440, 320, 1200}) {
            view.resize(width, 700);
            QTest::qWait(50);
            QVERIFY2(bar->maximum() == 0, qPrintable(QString("%1: %2 too wide").arg(width).arg(bar->maximum())));
            for (int i = 1; i < cards.size(); ++i) {
                QCOMPARE(cards[i]->x(), cards[0]->x());
                QVERIFY(cards[i]->y() >= cards[i - 1]->geometry().bottom());
            }
            // All numbers of a card are in one line if there is space
            QCOMPARE(top("firstWords") == top("waiting"), width >= 860);
        }
    }
    void nothingHasAnotherBackgroundThanItsCard() {
        SettingsManager::instance()->setSpeechModel("base");
        installModel(LocalModel::speech("base"));
        openPage();
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        QTRY_VERIFY(page()->findChild<QWidget*>("detectionStream"));
        QTest::qWait(50);
        const QImage image = page()->grab().toImage().scaled(page()->size());
        if (qEnvironmentVariableIsSet("PAGE_SHOT")) image.save(qEnvironmentVariable("PAGE_SHOT"));
        const QStringList names{"speechHeard", "firstWords", "ram", "detectionStream"};
        for (const QString& name : names) {
            auto* widget = page()->findChild<QWidget*>(name);
            const QPoint corner = widget->mapTo(page(), widget->rect().bottomRight());
            if (!image.rect().contains(corner)) continue;  // Further down on the page
            QCOMPARE(image.pixelColor(corner).name(), "#1f1f23");
        }
    }
    void aFailureIsExplained() {
        SettingsManager::instance()->setSpeechModel("tiny");  // Not installed
        openPage();
        const auto stream = CaptionService::instance()->createStream(PlatformType::Twitch, "alpha");
        QTRY_VERIFY(text("speech", "state").contains("Failed"));
        QVERIFY(text("speech", "problem").contains("speech model isn't downloaded"));
    }
};

QTEST_MAIN(TestModelStatus)
#include "test_model_status.moc"
