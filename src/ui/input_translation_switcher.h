#ifndef INPUT_TRANSLATION_SWITCHER_H
#define INPUT_TRANSLATION_SWITCHER_H

#include <QFrame>

class QLabel;

// PROTOTYPE: floats over the chats and switches between the layouts of InputTranslationLayout.
// It can be dragged out of the way
class InputTranslationSwitcher : public QFrame {
    Q_OBJECT

public:
    // At the top right of the area, which is in the window
    InputTranslationSwitcher(QWidget* area, QWidget* window);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    void step(int by);
    void updateText();
    void place();

    QWidget* const m_area;
    QLabel* m_name;
    QLabel* m_description;
    QPoint m_dragStart;
    bool m_isMoved = false;
};

#endif // INPUT_TRANSLATION_SWITCHER_H
