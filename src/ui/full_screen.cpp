#include "full_screen.h"
#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QShortcut>
#include <QWidget>

static constexpr int REST_DELAY = 2000;

FullScreen::FullScreen(QWidget* window, FullScreenContent* content, const QList<QWidget*>& around)
    : QObject(window)
    , m_window(window)
    , m_content(content)
    , m_around(around)
{
    m_restTimer.setSingleShot(true);
    m_restTimer.setInterval(REST_DELAY);
    connect(&m_restTimer, &QTimer::timeout, this, &FullScreen::onMouseRests);
    auto* shortcut = new QShortcut(QKeySequence(Qt::Key_F11), window);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [window] { toggle(window); });
    window->installEventFilter(this);
}

FullScreen::~FullScreen()
{
    hideCursor(false);
}

void FullScreen::toggle(QWidget* window)
{
    window->setWindowState(window->windowState() ^ Qt::WindowFullScreen);
}

void FullScreen::leave(QWidget* window)
{
    window->setWindowState(window->windowState() & ~Qt::WindowFullScreen);
}

bool FullScreen::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_window) {
        // The window manager can switch it too
        if (event->type() == QEvent::WindowStateChange) apply(m_window->isFullScreen());
        // Arrives here only if the focused widget has no use for it
        if (event->type() == QEvent::KeyPress && m_isFullScreen
            && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            leave(m_window);
            return true;
        }
    }
    if (m_isFullScreen && event->type() == QEvent::MouseMove && watched->isWidgetType()) {
        const QPoint pos = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
        if (pos != m_mousePos) {
            m_mousePos = pos;
            hideCursor(false);  // Also if the mouse is over another window now
            if (static_cast<QWidget*>(watched)->window() == m_window) {
                m_content->showControlsAt(pos);
                m_restTimer.start();
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

void FullScreen::apply(bool isFullScreen)
{
    if (isFullScreen == m_isFullScreen) return;
    m_isFullScreen = isFullScreen;

    if (isFullScreen) {
        for (auto* widget : m_around)
            if (!widget->isHidden()) m_hidden.append(widget);
        for (auto* widget : m_hidden) widget->hide();
        // Sees the mouse over every widget, also over those that don't track it
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
        for (auto* widget : m_hidden) widget->show();
        m_hidden.clear();
        m_restTimer.stop();
        hideCursor(false);
    }
    m_content->setFullScreen(isFullScreen);
    // Controls can also show because the mouse is over them already
    if (isFullScreen) m_restTimer.start();
}

void FullScreen::onMouseRests()
{
    // Not while a menu of the controls is open, something is dragged, or the mouse is about to click a button
    if (QApplication::activePopupWidget() || QApplication::mouseButtons() != Qt::NoButton
        || m_content->keepsControlsAt(QCursor::pos()))
        return m_restTimer.start();
    m_content->hideControls();
    const QWidget* atMouse = QApplication::widgetAt(QCursor::pos());
    if (atMouse && atMouse->window() == m_window) hideCursor(true);
}

void FullScreen::hideCursor(bool isHidden)
{
    if (isHidden == m_isCursorHidden) return;
    m_isCursorHidden = isHidden;
    // Many widgets have a cursor of their own, which the window's wouldn't replace
    if (isHidden) QApplication::setOverrideCursor(Qt::BlankCursor);
    else QApplication::restoreOverrideCursor();
}
