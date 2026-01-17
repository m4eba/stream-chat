#ifndef CHAT_WIDGET_H
#define CHAT_WIDGET_H

#include <QWidget>
#include <QVBoxLayout>
#include <QLabel>
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/connection_state.h"
#include "core/models/platform_type.h"
#include "chat_input.h"

class ChatPaintView;

class ChatWidget : public QWidget {
    Q_OBJECT

public:
    explicit ChatWidget(int tabIndex, QWidget* parent = nullptr);

    void addMessage(const ChatMessage& message);
    void handleEvent(ChatEventPtr event);
    void setConnectionState(ConnectionState state);
    void setChannelName(const QString& channelName);
    void setChannelId(const QString& channelId);
    void setAccountId(int accountId);
    void setPlatform(PlatformType platform);
    void refreshMessages(const QList<ChatMessage>& messages);
    void setAnonymous(bool anonymous);

    int tabIndex() const { return m_tabIndex; }

signals:
    void messageSent(const QString& message);
    void replySent(const QString& message, const QString& replyToId);

private slots:
    void onMessageSubmitted(const QString& message);
    void onReplySubmitted(const QString& message, const QString& replyToId);

private:
    void updateConnectionStatus();

    int m_tabIndex;
    QVBoxLayout* m_layout;
    ChatPaintView* m_chatView;
    ChatInput* m_chatInput;
    QWidget* m_inputContainer;
    QLabel* m_connectionLabel;

    ConnectionState m_connectionState = ConnectionState::Disconnected;
    bool m_isAnonymous = false;
};

#endif // CHAT_WIDGET_H
