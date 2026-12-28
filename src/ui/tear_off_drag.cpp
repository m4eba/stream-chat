#include "tear_off_drag.h"
#include <QApplication>
#include <QCursor>
#include <QDrag>
#include <QKeyEvent>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
class DragWatcher : public QObject {
public:
    bool isCancelled = false;
    bool isDroppedOnUs = false;

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Drop) isDroppedOnUs = true;
        if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
            isCancelled = true;
        return false;
    }
};

bool isOnOurWindow(const QPoint& globalPos)
{
    if (QApplication::topLevelAt(globalPos)) return true;
    // On X11 the title bar and the borders belong to the window manager
    const auto windows = QApplication::topLevelWidgets();
    return std::any_of(windows.begin(), windows.end(), [&](const QWidget* window) {
        return window->isVisible() && !window->isMinimized() && window->frameGeometry().contains(globalPos)
            && !window->geometry().contains(globalPos);
    });
}
}

DragEnd execTearOffDrag(QDrag* drag)
{
    DragWatcher watcher;
    qApp->installEventFilter(&watcher);
    // Again after Qt's drag filter, so that Escape is seen before Qt consumes it
    QTimer::singleShot(0, &watcher, [&watcher] { qApp->installEventFilter(&watcher); });
    const Qt::DropAction action = drag->exec(Qt::MoveAction | Qt::CopyAction);
#ifdef Q_OS_WIN
    // There Windows handles the keys during a drag, and Escape ends it while the key is still down
    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) watcher.isCancelled = true;
#endif

    if (watcher.isCancelled) return DragEnd::Kept;
    // The action alone doesn't say who took it: other programs can answer with a move too
    if (watcher.isDroppedOnUs) return action == Qt::MoveAction ? DragEnd::Moved : DragEnd::Kept;
    return isOnOurWindow(QCursor::pos()) ? DragEnd::Kept : DragEnd::Outside;
}
