#ifndef FILTER_WINDOW_H
#define FILTER_WINDOW_H

#include <QPointer>
#include <QWidget>
#include "core/models/connection_key.h"
#include "core/models/message_query.h"

class FilterView;
class QPushButton;

// Small floating window with a live filter, which can become a tab or a window of its own
class FilterWindow : public QWidget {
    Q_OBJECT

public:
    // Opens next to the click, or changes the query of the window that is already open. Chat is
    // where the name was clicked, if it was in one.
    static void open(QWidget* origin, const MessageQuery& query, const QPoint& globalPos,
                     const ConnectionKey& chat = {});

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    FilterWindow(const MessageQuery& query, QWidget* window);

    void setupUi(const MessageQuery& query);
    void setChat(const ConnectionKey& chat);
    void updateActions();
    QString user() const;  // If the filter is for exactly one
    void openAsWindow();
    void insertMention();

    static QPointer<FilterWindow> s_open;

    ConnectionKey m_chat;
    QPoint m_dragOffset;
    bool m_dragging = false;

    FilterView* m_view;
    QPushButton* m_mentionButton;
    QPushButton* m_copyButton;
};

#endif // FILTER_WINDOW_H
