#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QFontDatabase>
#include <QIcon>
#include <QDir>
#include <QStandardPaths>
#include <QStringEncoder>
#include <QLibraryInfo>
#include <QResource>
#include <QTimer>
#include "database/database.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/image_cache.h"
#include "services/sync_manager.h"
#include "services/live_status_service.h"
#include "services/message_history.h"
#include "qml_bridge.h"
#include "chat_message_model.h"
#include "channel_list_model.h"
#include "account_list_model.h"
#include "message_painted_item.h"
#include "video_player.h"
#include "video_texture_item.h"
#include "http_client.h"
#include "exo_player_bridge.h"

#ifdef Q_OS_ANDROID
// Braille (common in chat art) and many symbols are only in this system font.
// Android has a second, smaller font with the same name, and Qt only keeps one
// of them, so load it under a name of its own.
static void addSymbolFont()
{
    QFile file("/system/fonts/NotoSansSymbols-Regular-Subsetted.ttf");
    if (!file.open(QIODevice::ReadOnly)) return;
    QByteArray font = file.readAll();

    // Font names are UTF-16BE; the new one has to have the same length
    QStringEncoder utf16(QStringEncoder::Utf16BE);
    const QByteArray systemName = utf16(u"Noto Sans Symbols");
    const QByteArray ownName = utf16(u"Chat Symbols Font");
    font.replace(systemName, ownName);

    const int id = QFontDatabase::addApplicationFontFromData(font);
    for (const QString& family : QFontDatabase::applicationFontFamilies(id)) {
        QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Braille, family);
        QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Common, family);
    }
}
#endif

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

#ifdef Q_OS_ANDROID
    // Check if the rcc bundle was loaded by Qt
    QFile bundleFile("assets:/android_rcc_bundle.rcc");
    qDebug() << "RCC bundle file exists:" << bundleFile.exists();
    if (bundleFile.exists()) {
        qDebug() << "Bundle file size:" << bundleFile.size();
    }

    // Try to manually register the bundle if Qt didn't
    QString bundlePath = "assets:/android_rcc_bundle.rcc";
    bool registered = QResource::registerResource(bundlePath, "/android_rcc_bundle");
    qDebug() << "Manual RCC bundle registration result:" << registered;

    // If that didn't work, try with different mount point
    if (!registered) {
        registered = QResource::registerResource(bundlePath);
        qDebug() << "Second attempt (no mount point):" << registered;
    }
#endif

    // Set application metadata
    QCoreApplication::setOrganizationName("StreamChat");
    QCoreApplication::setApplicationName("StreamChat");
    QCoreApplication::setApplicationVersion("1.0.0");

    // The app is always dark; Material is the default style on Android
    qputenv("QT_QUICK_CONTROLS_MATERIAL_THEME", "Dark");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_ACCENT", "#9147ff");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_BACKGROUND", "#1f1f23");

#ifdef Q_OS_ANDROID
    // In landscape the keyboard would cover the app with a text view of its own
    qputenv("QT_ANDROID_NO_FULLSCREEN_KEYBOARD", "1");

    addSymbolFont();
#endif

    // Initialize database
    if (!Database::instance()->initialize()) {
        qCritical() << "Failed to initialize database";
        return 1;
    }

    // Initialize singletons
    SettingsManager::instance();
    AccountManager::instance();
    ChannelStore::instance()->initialize();
    ChatTabManager::instance();
    MessageHistory::instance()->start();
    ImageCache::instance();
    SyncManager::instance();
    HttpClient::instance();
    LiveStatusService::instance()->start();  // Start polling for live status

    // Register QML types
    qmlRegisterSingletonType<QmlBridge>("StreamChat", 1, 0, "Bridge", &QmlBridge::create);
    qmlRegisterType<ChatMessageModel>("StreamChat", 1, 0, "ChatMessageModel");
    qmlRegisterType<ChannelListModel>("StreamChat", 1, 0, "ChannelListModel");
    qmlRegisterType<AccountListModel>("StreamChat", 1, 0, "AccountListModel");
    qmlRegisterType<MessagePaintedItem>("StreamChat", 1, 0, "MessagePaintedItem");
    qmlRegisterType<VideoPlayer>("StreamChat", 1, 0, "VideoPlayer");
    qmlRegisterType<VideoTextureItem>("StreamChat", 1, 0, "VideoTextureItem");
    qmlRegisterSingletonInstance("StreamChat", 1, 0, "ExoPlayer", ExoPlayerBridge::instance());

    // Create QML engine
    QQmlApplicationEngine engine;
    bool hasQmlWarnings = false;
    QObject::connect(&engine, &QQmlEngine::warnings, &app,
                     [&hasQmlWarnings](const QList<QQmlError>&) { hasQmlWarnings = true; });

#ifdef Q_OS_ANDROID
    QString libDir = QCoreApplication::applicationDirPath();

    // Add plugin path (where the .so files are)
    engine.addPluginPath(libDir);

    // Add the rcc bundle path explicitly (Qt bundles QML modules here)
    engine.addImportPath("qrc:/android_rcc_bundle/qml");

    // Also add the lib directory for native QML plugins
    engine.addImportPath(libDir);

    qDebug() << "App lib dir:" << libDir;

    // List contents of lib directory to verify plugins exist
    QDir libDirObj(libDir);
    QStringList plugins = libDirObj.entryList(QStringList() << "libqml*Window*.so", QDir::Files);
    qDebug() << "Window plugins in lib dir:" << plugins;
#endif

    // Debug: Log QML import paths
    qDebug() << "QML import paths:" << engine.importPathList();
    qDebug() << "Plugin paths:" << engine.pluginPathList();
    qDebug() << "Library paths:" << QCoreApplication::libraryPaths();

    // Check if rcc bundle resources exist
    QDir rccDir(":/android_rcc_bundle/qml");
    if (rccDir.exists()) {
        qDebug() << "RCC bundle exists at qrc:/android_rcc_bundle/qml";
        qDebug() << "RCC bundle contents:" << rccDir.entryList();
    } else {
        qDebug() << "WARNING: RCC bundle NOT FOUND at qrc:/android_rcc_bundle/qml";
    }

    // Check QtQuick directory specifically
    QDir qtQuickDir(":/android_rcc_bundle/qml/QtQuick");
    if (qtQuickDir.exists()) {
        qDebug() << "QtQuick module exists in RCC:" << qtQuickDir.entryList();
    }

    // Check QtQuick.Window
    QDir windowDir(":/android_rcc_bundle/qml/QtQuick/Window");
    if (windowDir.exists()) {
        qDebug() << "QtQuick.Window exists:" << windowDir.entryList();
    } else {
        qDebug() << "WARNING: QtQuick/Window NOT FOUND in RCC bundle";
    }

    // Set context properties
    engine.rootContext()->setContextProperty("bridge", QmlBridge::instance());
    engine.rootContext()->setContextProperty("channelModel", QmlBridge::instance()->channelListModel());
    engine.rootContext()->setContextProperty("accountModel", QmlBridge::instance()->accountListModel());

    // Load main QML file
    // With qt_standard_project_setup(REQUIRES 6.5), QML files are at qrc:/qt/qml/ModuleName/path
    const QUrl url(QStringLiteral("qrc:/qt/qml/StreamChat/src/qml/main.qml"));

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        }, Qt::QueuedConnection);

    engine.load(url);
    if (app.arguments().contains("--smoke-test")) {
        if (engine.rootObjects().isEmpty()) return 1;
        QTimer::singleShot(100, &app, [&app, &hasQmlWarnings]() {
            app.exit(hasQmlWarnings ? 1 : 0);
        });
    }

    int result = app.exec();

    // Cleanup
    MessageHistory::instance()->flush();
    Database::instance()->close();

    return result;
}
