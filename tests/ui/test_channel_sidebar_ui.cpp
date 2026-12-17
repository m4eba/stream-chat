#include <QtTest>
#include "helpers/desktop_test_harness.h"
#include "services/channel_store.h"

class TestChannelSidebarUI : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    ChannelTileWidget* tile(const QString& name) {
        for (auto* tile : app->window()->findChildren<ChannelTileWidget*>())
            if (tile->channelName() == name) return tile;
        return nullptr;
    }
private slots:
    void initTestCase() { app = std::make_unique<DesktopTestHarness>(); }
    void cleanup() { app->clear(); }
    void storeChangesUpdateTheActualTile() {
        app->open("alpha");
        auto* channel = tile("alpha");
        QVERIFY(channel);
        const ChannelKey key{PlatformType::Twitch, "alpha"};
        ChannelStore::instance()->setLiveStatus(key, true, 123);
        QVERIFY(channel->isLive());
        ChannelStore::instance()->setFavorite(key, true);
        QVERIFY(channel->isFavorite());
        ChannelStore::instance()->setLiveStatus(key, false, 0);
        QVERIFY(!channel->isLive());
    }
    void deletingAChannelRemovesItsSidebarTile() {
        app->open("alpha");
        QVERIFY(tile("alpha"));
        ChannelStore::instance()->removeChannel({PlatformType::Twitch, "alpha"});
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!tile("alpha"));
    }
};
QTEST_MAIN(TestChannelSidebarUI)
#include "test_channel_sidebar_ui.moc"
