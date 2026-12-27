#ifndef CHAT_WIDGET_H
#define CHAT_WIDGET_H

#include <QWidget>
#include <QVBoxLayout>
#include <QLabel>
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/connection_state.h"
#include "core/models/platform_type.h"
#include "ui/split/split_tree.h"
#include "chat_input.h"

class ChatPaintView;

class ChatWidget : public QWidget {
    Q_OBJECT

public:
    explicit ChatWidget(int tabDbId, QWidget* parent = nullptr);

    void addMessage(const ChatMessage& message);
    void setTranslation(const QString& messageId, const QString& translation);
    void handleEvent(ChatEventPtr event);
    void setConnectionState(ConnectionState state);
    void setChannelName(const QString& channelName);
    void setChannelId(const QString& channelId);
    void setAccountId(int accountId);
    void setPlatform(PlatformType platform);
    void setChannel(const ChannelKey& channel, const QString& channelName);  // To translate messages to it
    void refreshMessages(const QList<ChatMessage>& messages);
    void setAnonymous(bool anonymous);
    void setReadOnly();  // For chats that nobody can write to. They have their own status
    void showStatus(const QString& text);
    void setControlsTop(int top);
    void insertMention(const QString& username);
    bool scrollToMessage(const QString& messageId);
    bool isAnonymous() const { return m_isAnonymous; }
    void setDropsEnabled(bool enabled);  // Disable drops on this widget and its chat view

    int tabDbId() const { return m_tabDbId; }

signals:
    void messageSent(const QString& message);
    void replySent(const QString& message, const QString& replyToId);
    void dropReceived(QDropEvent* event, DropZone zone);
    void userClicked(const QString& username, const QPoint& globalPos);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private slots:
    void onMessageSubmitted(const QString& message);
    void onReplySubmitted(const QString& message, const QString& replyToId);

private:
    void updateConnectionStatus();
    DropZone detectDropZone(const QPoint& pos) const;

    int m_tabDbId;
    QVBoxLayout* m_layout;
    ChatPaintView* m_chatView;
    ChatInput* m_chatInput;
    QWidget* m_inputContainer;
    QLabel* m_connectionLabel;

    ConnectionState m_connectionState = ConnectionState::Disconnected;
    bool m_isAnonymous = false;
    bool m_dropHighlight = false;
};

#endif // CHAT_WIDGET_H
