#ifndef CHAT_INPUT_H
#define CHAT_INPUT_H

#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QLabel>
#include "core/models/platform_type.h"

class EmotePicker;

class ChatInput : public QWidget {
    Q_OBJECT

public:
    explicit ChatInput(QWidget* parent = nullptr);

    void setEnabled(bool enabled);
    void setAnonymous(bool anonymous);
    void setReplyTo(const QString& messageId, const QString& username);
    void clearReply();
    void setChannelId(const QString& channelId);
    void setAccountId(int accountId);
    void setPlatform(PlatformType platform);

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
    void onEmoteButtonClicked();
    void onEmoteSelected(const QString& emoteCode);

private:
    void trackEmoteUsage(const QString& message);
    QHBoxLayout* m_layout;
    QLineEdit* m_input;
    QPushButton* m_emoteButton;
    QPushButton* m_sendButton;
    QWidget* m_replyWidget;
    QLabel* m_replyLabel;
    QPushButton* m_cancelReplyButton;

    EmotePicker* m_emotePicker;
    QString m_channelId;
    int m_accountId = 0;
    QString m_replyToId;
    QString m_replyToUsername;
};

#endif // CHAT_INPUT_H
