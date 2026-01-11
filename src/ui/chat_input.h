#ifndef CHAT_INPUT_H
#define CHAT_INPUT_H

#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QLabel>

class ChatInput : public QWidget {
    Q_OBJECT

public:
    explicit ChatInput(QWidget* parent = nullptr);

    void setEnabled(bool enabled);
    void setAnonymous(bool anonymous);
    void setReplyTo(const QString& messageId, const QString& username);
    void clearReply();

    QString text() const;
    void clear();
    void setFocus();

signals:
    void messageSubmitted(const QString& message);
    void replySubmitted(const QString& message, const QString& replyToId);
    void replyCancelled();

private slots:
    void onSendClicked();
    void onReturnPressed();

private:
    QHBoxLayout* m_layout;
    QLineEdit* m_input;
    QPushButton* m_sendButton;
    QWidget* m_replyWidget;
    QLabel* m_replyLabel;
    QPushButton* m_cancelReplyButton;

    QString m_replyToId;
    QString m_replyToUsername;
};

#endif // CHAT_INPUT_H
