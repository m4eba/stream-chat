#include <QtTest>
#include <QLabel>
#include <QPushButton>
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
    // Of the card "speech" or "translation"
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
