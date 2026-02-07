#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include <QObject>
#include <QList>
#include <QPoint>

class ChatWindow;

/**
 * WindowManager manages ChatWindow instances.
 *
 * Responsibilities:
 * - Creating new ChatWindows (via Ctrl+N or drag-to-desktop)
 * - Tracking all open ChatWindows
 * - Saving/restoring window states on app quit/start
 * - Removing windows when they're explicitly closed (X button)
 */
class WindowManager : public QObject {
    Q_OBJECT

public:
    static WindowManager* instance();

    // Create a new ChatWindow
    ChatWindow* createWindow(const QPoint& position = QPoint());

    // Get all open windows
    QList<ChatWindow*> windows() const { return m_windows; }

    // Save all windows that should persist
    void saveAllWindows();

    // Restore windows from saved state (called at startup)
    void restoreWindows();

    // Close all windows (called on app quit)
    void closeAllWindows();

    // Get list of saved window IDs
    QStringList savedWindowIds() const;

    // Remove a window from saved state
    void removeSavedWindow(const QString& windowId);

signals:
    void windowCreated(ChatWindow* window);
    void windowClosed(const QString& windowId);

private slots:
    void onWindowClosed(const QString& windowId);

private:
    explicit WindowManager(QObject* parent = nullptr);

    static WindowManager* s_instance;
    QList<ChatWindow*> m_windows;
};

#endif // WINDOW_MANAGER_H
