#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QIcon>
#include "database/database.h"
#include "services/settings_manager.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/image_cache.h"
#include "services/sync_manager.h"
#include "qml_bridge.h"
#include "chat_message_model.h"
#include "channel_list_model.h"
#include "account_list_model.h"
#include "http_client.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Set application metadata
    QCoreApplication::setOrganizationName("StreamChat");
    QCoreApplication::setApplicationName("StreamChat");
    QCoreApplication::setApplicationVersion("1.0.0");

    // Set Material style for Android
    QQuickStyle::setStyle("Material");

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
    ImageCache::instance();
    SyncManager::instance();
    HttpClient::instance();

    // Register QML types
    qmlRegisterSingletonType<QmlBridge>("StreamChat", 1, 0, "Bridge", &QmlBridge::create);
    qmlRegisterType<ChatMessageModel>("StreamChat", 1, 0, "ChatMessageModel");
    qmlRegisterType<ChannelListModel>("StreamChat", 1, 0, "ChannelListModel");
    qmlRegisterType<AccountListModel>("StreamChat", 1, 0, "AccountListModel");

    // Create QML engine
    QQmlApplicationEngine engine;

    // Set context properties
    engine.rootContext()->setContextProperty("bridge", QmlBridge::instance());
    engine.rootContext()->setContextProperty("channelModel", QmlBridge::instance()->channelListModel());
    engine.rootContext()->setContextProperty("accountModel", QmlBridge::instance()->accountListModel());

    // Load main QML file
    const QUrl url(QStringLiteral("qrc:/StreamChat/src/qml/main.qml"));

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        }, Qt::QueuedConnection);

    engine.load(url);

    int result = app.exec();

    // Cleanup
    Database::instance()->close();

    return result;
}
