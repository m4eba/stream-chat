#include <QApplication>
#include <QIcon>
#include "database/database.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/image_cache.h"
#include "ui/main_window.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Set application metadata
    QCoreApplication::setOrganizationName("StreamChat");
    QCoreApplication::setApplicationName("StreamChat");
    QCoreApplication::setApplicationVersion("1.0.0");

    // Initialize database
    if (!Database::instance()->initialize()) {
        qCritical() << "Failed to initialize database";
        return 1;
    }

    // Initialize singletons
    SettingsManager::instance();
    AccountManager::instance();
    ChannelStore::instance()->initialize();  // Load sidebar channels from DB
    ChatTabManager::instance();
    ImageCache::instance();

    // Create and show main window
    MainWindow window;
    window.show();

    int result = app.exec();

    // Cleanup
    Database::instance()->close();

    return result;
}
