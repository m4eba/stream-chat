#include <QApplication>
#include <QDropEvent>
#include <QMimeData>
#include <QWidget>
#include <cstdio>

// The window of another program: takes whatever is dropped on it with the given action, or refuses it
class ForeignWindow : public QWidget {
public:
    explicit ForeignWindow(Qt::DropAction action) : m_action(action) { setAcceptDrops(true); }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override { answer(event); }
    void dragMoveEvent(QDragMoveEvent* event) override { answer(event); }
    void dropEvent(QDropEvent* event) override
    {
        answer(event);
        std::puts("dropped");
        std::fflush(stdout);
    }

private:
    void answer(QDropEvent* event)
    {
        event->setDropAction(m_action);
        event->setAccepted(m_action != Qt::IgnoreAction);
    }

    Qt::DropAction m_action;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    const QStringList args = app.arguments();  // Action, x, y, width, height
    if (args.size() != 6) return 1;
    ForeignWindow window(args[1] == "move" ? Qt::MoveAction : args[1] == "copy" ? Qt::CopyAction : Qt::IgnoreAction);
    window.setGeometry(args[2].toInt(), args[3].toInt(), args[4].toInt(), args[5].toInt());
    window.show();
    std::puts("ready");
    std::fflush(stdout);
    return app.exec();
}
