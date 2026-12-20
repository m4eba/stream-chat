#ifndef FIND_BAR_H
#define FIND_BAR_H

#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class ChatPaintView;
class QLabel;
class QLineEdit;
class QPushButton;

// Floats over a message list and finds text in the messages that are loaded in it
class FindBar : public QWidget {
    Q_OBJECT

public:
    // Ctrl+F in the window and in its floating filter
    static void addShortcut(QWidget* window);
    // Opens it on the list that belongs to the focused widget
    static void open(QWidget* window);

protected:
    void closeEvent(QCloseEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    explicit FindBar(ChatPaintView* view);

    void activate();
    void place();
    void search(bool jump);
    void step(int direction);  // -1 is older
    void show(int index, bool jump);

    ChatPaintView* m_view;
    QPointer<QWidget> m_previousFocus;
    QStringList m_found;  // Message IDs, oldest first
    QString m_current;
    QTimer m_updateTimer;  // Collects new messages

    QLineEdit* m_edit;
    QLabel* m_countLabel;
    QPushButton* m_olderButton;
    QPushButton* m_newerButton;
};

#endif // FIND_BAR_H
