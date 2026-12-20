#ifndef FULL_SCREEN_H
#define FULL_SCREEN_H

#include <QList>
#include <QObject>
#include <QPoint>
#include <QTimer>

class QWidget;

// What a window shows in full screen: the panes of a tab, or the videos of a player window
class FullScreenContent {
public:
    virtual ~FullScreenContent() = default;

    // Controls are over the content in full screen, and hidden at first
    virtual void setFullScreen(bool isFullScreen) = 0;
    // Shows the controls of what is at this position, and hides those of the rest
    virtual void showControlsAt(const QPoint& globalPos) = 0;
    virtual void hideControls() = 0;
    // Controls that stay while the mouse rests on them
    virtual bool keepsControlsAt(const QPoint& globalPos) const = 0;
};

// Leaves only the content of a window while it is full screen. Its controls show while the mouse moves
// over it. F11 switches it, Esc ends it.
class FullScreen : public QObject {
    Q_OBJECT

public:
    // The window loses the widgets in `around` while it is full screen
    FullScreen(QWidget* window, FullScreenContent* content, const QList<QWidget*>& around = {});
    ~FullScreen() override;

    static void toggle(QWidget* window);
    static void leave(QWidget* window);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void apply(bool isFullScreen);
    void onMouseRests();
    void hideCursor(bool isHidden);

    QWidget* m_window;
    FullScreenContent* m_content;
    QList<QWidget*> m_around;
    QList<QWidget*> m_hidden;  // Those that were visible before
    QTimer m_restTimer;
    QPoint m_mousePos;
    bool m_isFullScreen = false;
    bool m_isCursorHidden = false;
};

#endif // FULL_SCREEN_H
