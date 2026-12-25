#include <QApplication>
#include <QIcon>
#include "database/database.h"
#include "emotes/emote_cache.h"
#include "vod/storyboards.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/chat_connection_manager.h"
#include "services/image_cache.h"
#include "services/window_manager.h"
#ifdef HAVE_MULTIMEDIA
#include "captions/caption_service.h"
#endif
#include "core/shared_network.h"
#include "translation/translation_client.h"
#include "core/single_instance.h"
#include "ui/main_window.h"
#include "ui/split/register_views.h"
#include <QTimer>
#ifdef __GLIBC__
#include <malloc.h>
#endif

int main(int argc, char *argv[])
{
    Q_INIT_RESOURCE(resources);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);  // Videos can move to other windows
    QApplication app(argc, argv);

    // Set application metadata
    QCoreApplication::setOrganizationName("");
    QCoreApplication::setApplicationName("StreamChat");
    QCoreApplication::setApplicationVersion(STREAMCHAT_VERSION);
    QApplication::setWindowIcon(QIcon(":/streamchat.png"));
    QApplication::setDesktopFileName("io.github.m4eba.StreamChat");  // Wayland takes the icon from there

    // Check for single instance
    SingleInstance instance("StreamChat");
    if (!instance.tryStart()) {
        // Another instance is running - raise its main window and exit
        instance.sendMessage("raise");
        return 0;
    }

    // Initialize database
    if (!Database::instance()->initialize()) {
        qCritical() << "Failed to initialize database";
        return 1;
    }

    // Initialize singletons
    SettingsManager::instance();
    AccountManager::instance();
    ChannelStore::instance()->initialize();  // Load sidebar channels from DB
    registerViews();
    ChatTabManager::instance();
    ImageCache::instance();

    int result = 0;
    {
        // Create and show main window
        MainWindow mainWindow;
        mainWindow.show();

        // Restore any saved ChatWindows
        WindowManager::instance()->restoreWindows();

        // Handle messages from secondary instances
        QObject::connect(&instance, &SingleInstance::messageReceived, &mainWindow, [&mainWindow](const QString& msg) {
            if (msg == "raise") {
                mainWindow.raise();
                mainWindow.activateWindow();
            }
        });

#ifdef __GLIBC__
        // Video players free large buffers from many threads, and glibc keeps that memory
        // for each thread: hundreds of MB after opening some streams.
        QTimer trimTimer;
        QObject::connect(&trimTimer, &QTimer::timeout, [] { malloc_trim(0); });
        trimTimer.start(60 * 1000);
#endif

        result = app.exec();
    }

    // Note: ChatWindows are saved and closed in MainWindow::closeEvent

    // Cleanup
#ifdef HAVE_MULTIMEDIA
    CaptionService::shutdown();
#endif
    Storyboards::shutdown();
    TranslationClient::shutdown();
    EmoteCache::shutdown();
    ChatConnectionManager::shutdown();
    AccountManager::shutdown();
    shutdownSharedNetwork();
    Database::instance()->close();

    return result;
}
