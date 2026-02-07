#include "window_manager.h"
#include "ui/chat_window.h"
#include <QSettings>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcWindowMgr, "services.windowmanager")

WindowManager* WindowManager::s_instance = nullptr;

WindowManager* WindowManager::instance()
{
    if (!s_instance) {
        s_instance = new WindowManager();
    }
    return s_instance;
}

WindowManager::WindowManager(QObject* parent)
    : QObject(parent)
{
}

ChatWindow* WindowManager::createWindow(const QPoint& position)
{
    ChatWindow* window = new ChatWindow();
    window->setAttribute(Qt::WA_DeleteOnClose);

    if (!position.isNull()) {
        window->move(position);
    }

    connect(window, &ChatWindow::windowClosed, this, &WindowManager::onWindowClosed);

    m_windows.append(window);
    emit windowCreated(window);

    return window;
}

void WindowManager::saveAllWindows()
{
    QSettings settings;

    qCDebug(lcWindowMgr) << "saveAllWindows: saving" << m_windows.size() << "windows";

    // Collect windows that should be saved
    QStringList windowIds;
    for (ChatWindow* window : m_windows) {
        qCDebug(lcWindowMgr) << "  Window" << window->windowId()
                             << "shouldSave:" << window->shouldSaveOnQuit()
                             << "tabs:" << window->tabChatWidget()->tabCount();
        if (window->shouldSaveOnQuit()) {
            window->saveState();
            windowIds.append(window->windowId());
        }
    }

    settings.setValue("chatWindows/ids", windowIds);
    settings.sync();  // Ensure settings are written to disk
    qCDebug(lcWindowMgr) << "saveAllWindows: saved window IDs:" << windowIds;
}

void WindowManager::restoreWindows()
{
    QSettings settings;
    QStringList windowIds = settings.value("chatWindows/ids").toStringList();

    qCDebug(lcWindowMgr) << "restoreWindows: found" << windowIds.size() << "saved window IDs:" << windowIds;

    for (const QString& windowId : windowIds) {
        qCDebug(lcWindowMgr) << "  Restoring window:" << windowId;

        ChatWindow* window = new ChatWindow(windowId);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->restoreState();

        connect(window, &ChatWindow::windowClosed, this, &WindowManager::onWindowClosed);

        m_windows.append(window);

        // Only show if it has tabs
        int tabCount = window->tabChatWidget()->tabCount();
        qCDebug(lcWindowMgr) << "    Window has" << tabCount << "tabs";

        if (tabCount > 0) {
            window->show();
            emit windowCreated(window);
            qCDebug(lcWindowMgr) << "    Window shown";
        } else {
            // No tabs, remove this window
            m_windows.removeOne(window);
            removeSavedWindow(windowId);
            delete window;
            qCDebug(lcWindowMgr) << "    Window deleted (no tabs)";
        }
    }
}

void WindowManager::closeAllWindows()
{
    // Close all windows without triggering save removal
    for (ChatWindow* window : m_windows) {
        window->disconnect(this);  // Prevent onWindowClosed from being called
        window->close();
    }
    m_windows.clear();
}

QStringList WindowManager::savedWindowIds() const
{
    QSettings settings;
    return settings.value("chatWindows/ids").toStringList();
}

void WindowManager::removeSavedWindow(const QString& windowId)
{
    QSettings settings;

    // Remove from list
    QStringList ids = settings.value("chatWindows/ids").toStringList();
    ids.removeAll(windowId);
    settings.setValue("chatWindows/ids", ids);

    // Remove window-specific settings
    QString prefix = QString("chatWindows/%1/").arg(windowId);
    settings.remove(prefix + "geometry");
    settings.remove(prefix + "tabKeys");
    settings.remove(prefix + "tabNames");
    settings.remove(prefix + "activeTabId");
}

void WindowManager::onWindowClosed(const QString& windowId)
{
    // Find and remove the window from our list
    for (int i = 0; i < m_windows.size(); ++i) {
        if (m_windows[i]->windowId() == windowId) {
            m_windows.removeAt(i);
            break;
        }
    }

    // Remove from saved state (explicit close = destroy)
    removeSavedWindow(windowId);

    emit windowClosed(windowId);
}
