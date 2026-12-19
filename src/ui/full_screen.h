#ifndef FULL_SCREEN_H
#define FULL_SCREEN_H

#include <QList>
#include <QObject>
#include <QPoint>
#include <QTimer>

class QWidget;
class SplitContainer;

// Leaves only the panes of a window while it is full screen. Their headers and controls show while the
// mouse moves over them. F11 switches it, Esc ends it.
class FullScreen : public QObject {
    Q_OBJECT

public:
    // The window loses the widgets in `around` while it is full screen
    FullScreen(QWidget* window, SplitContainer* panes, const QList<QWidget*>& around);

    static void toggle(QWidget* window);
    static void leave(QWidget* window);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void apply(bool isFullScreen);
    void onMouseRests();

    QWidget* m_window;
    SplitContainer* m_panes;
    QList<QWidget*> m_around;
    QList<QWidget*> m_hidden;  // Those that were visible before
    QTimer m_restTimer;
    QPoint m_mousePos;
    bool m_isFullScreen = false;
};

#endif // FULL_SCREEN_H
