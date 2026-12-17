#include "desktop_test_harness.h"
#include "services/settings_manager.h"
#include "ui/settings_dialog.h"
#include <QApplication>
#include <QComboBox>
#include <QSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QtTest>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (argc != 3) return 2;
    DesktopTestHarness session(QString::fromLocal8Bit(argv[1]));
    if (QString::fromLocal8Bit(argv[2]) == "seed") {
        const int account = session.addAccount("session-user");
        if (!account) return 3;
        const int first = session.open("alpha", account);
        const int second = session.open("bravo", account);
        auto* manager = ChatTabManager::instance();
        manager->addPaneToTab(first, {PlatformType::Twitch, "bravo", account}, "bravo",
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
