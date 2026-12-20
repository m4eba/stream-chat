#include "desktop_test_harness.h"
#include "services/settings_manager.h"
#include "ui/settings_dialog.h"
#include "vod/vod_views.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QtTest>

namespace {
int runSession(char** argv)
{
    DesktopTestHarness session(QString::fromLocal8Bit(argv[1]));
    const QString mode = QString::fromLocal8Bit(argv[2]);
    if (mode == "seed-vods") {
        auto* manager = ChatTabManager::instance();
        const int tab = manager->openView(VodViews::list(PlatformType::Twitch, "alpha"), "alpha");
        for (const ViewKey& view : {VodViews::chat(PlatformType::Twitch, "alpha", "77"),
                                    VodViews::player(PlatformType::Twitch, "alpha", "77")})
            manager->addPaneToTab(tab, view, "alpha", manager->tab(tab)->splitTree.rootId(), SplitDirection::Vertical, false);
    }
    if (mode == "seed") {
        const int account = session.addAccount("session-user");
        if (!account) return 3;
        const int first = session.open("alpha", account);
        const int second = session.open("bravo", account);
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(first, ViewKey::chat({PlatformType::Twitch, "bravo", account}), "bravo",
                             manager->tab(first)->splitTree.rootId(), SplitDirection::Horizontal, false);
        manager->closeTab(second);
        manager->setTabCustomName(first, "Saved desk");
        manager->setActiveTab(first);
        SettingsDialog settings(session.window());
        settings.show();
        auto* font = settings.findChild<QComboBox*>("chatFontSize");
        auto* history = settings.findChild<QSpinBox*>("messageHistoryLimit");
        if (!font || !history) return 4;
        font->setCurrentIndex(font->findData(16));
        history->setValue(700);
        QTest::mouseClick(DesktopTestHarness::button(&settings, "Apply"), Qt::LeftButton);
    }
    QCoreApplication::processEvents();
    const auto snapshot = session.snapshot();
    session.window()->close();
    QFile file(session.root() + "/snapshot.json");
    if (!file.open(QIODevice::WriteOnly)) return 5;
    file.write(QJsonDocument(snapshot).toJson());
    return 0;
}

// A network thread that outlives the session can crash while QApplication is destroyed.
bool networkThreadRunning()
{
    const QDir tasks("/proc/self/task");
    for (const auto& id : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile name(tasks.filePath(id + "/comm"));
        if (name.open(QIODevice::ReadOnly) && name.readAll().startsWith("QNetworkAccess")) return true;
    }
    return false;
}
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (argc != 3) return 2;
    const int result = runSession(argv);
    // A finished thread can stay listed in /proc for a moment.
    if (result == 0 && !QTest::qWaitFor([] { return !networkThreadRunning(); }, 2000)) {
        qWarning() << "Network threads still run after the session was closed";
        return 6;
    }
    return result;
}
