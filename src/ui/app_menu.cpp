#include "app_menu.h"

AppMenu::AppMenu(QWidget* parent)
    : QMenu(parent)
{
    // Needed for the rounded corners
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setStyleSheet(R"(
        QMenu {
            background-color: #26262c;
            border: 1px solid #3f3f46;
            border-radius: 8px;
            padding: 4px;
        }
        QMenu::item {
            background-color: transparent;
            color: #efeff1;
            font-size: 12px;
            padding: 6px 24px 6px 8px;
            border-radius: 5px;
        }
        QMenu::item:selected {
            background-color: #3a3a44;
        }
        QMenu::item:disabled {
            color: #71717a;
        }
        QMenu::icon {
            padding-left: 8px;
        }
        QMenu::right-arrow {
            image: url(:/icons/chevron-right.svg);
            width: 14px;
            height: 14px;
            margin-right: 4px;
        }
        QMenu::separator {
            height: 1px;
            background-color: #3f3f46;
            margin: 4px 8px;
        }
    )");
}

AppMenu* AppMenu::addSubmenu(const QIcon& icon, const QString& title)
{
    auto* submenu = new AppMenu(this);
    submenu->setTitle(title);
    submenu->setIcon(icon);
    addMenu(submenu);
    return submenu;
}
