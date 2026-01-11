#ifndef CHAT_MESSAGE_WIDGET_H
#define CHAT_MESSAGE_WIDGET_H

#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include "core/models/chat_message.h"

class ChatMessageWidget : public QWidget {
    Q_OBJECT

public:
    explicit ChatMessageWidget(const ChatMessage& message, QWidget* parent = nullptr);

    ChatMessage message() const { return m_message; }
    void setDeleted(bool deleted);

signals:
    void replyClicked(const QString& messageId, const QString& username);
    void usernameClicked(const QString& username);

protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void buildLayout();
    QWidget* createContentWidget();
    QString formatTimestamp() const;

    ChatMessage m_message;
    QHBoxLayout* m_layout;
    QLabel* m_timestampLabel;
    QLabel* m_usernameLabel;
    QWidget* m_contentWidget;

    bool m_isDeleted = false;
    bool m_isHighlighted = false;
};

#endif // CHAT_MESSAGE_WIDGET_H
