#ifndef APP_MENU_H
#define APP_MENU_H

#include <QMenu>

// Context menu in the app's style. The style is set on the menu itself, so the
// background rules of the widget it belongs to don't leak into it.
class AppMenu : public QMenu {
public:
    explicit AppMenu(QWidget* parent = nullptr);

    AppMenu* addSubmenu(const QIcon& icon, const QString& title);
};

#endif // APP_MENU_H
