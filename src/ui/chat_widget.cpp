#include "chat_widget.h"
#include "chat/chat_paint_view.h"
#include "services/settings_manager.h"

ChatWidget::ChatWidget(int tabDbId, QWidget* parent)
    : QWidget(parent)
    , m_tabDbId(tabDbId)
    , m_layout(new QVBoxLayout(this))
    , m_chatView(new ChatPaintView(this))
    , m_chatInput(new ChatInput(this))
    , m_connectionLabel(new QLabel(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Main chat area styling
    setStyleSheet("background-color: #18181b;");

    // Connection status banner - modern styling
    m_connectionLabel->setObjectName("chatStatus");
    m_connectionLabel->setAlignment(Qt::AlignCenter);
    m_connectionLabel->setWordWrap(true);
    m_connectionLabel->setStyleSheet(
        "background-color: #26262c; "
        "color: #efeff1; "
        "padding: 8px 16px; "
        "font-size: 12px; "
        "font-weight: 500;"
    );
    m_connectionLabel->hide();
    m_layout->addWidget(m_connectionLabel);

    // Custom painted chat view
    m_layout->addWidget(m_chatView, 1);

    // Connect chat view signals
    connect(m_chatView, &ChatPaintView::replyClicked, this, [this](const QString& id, const QString& username) {
        m_chatInput->setReplyTo(id, username);
    });

    connect(m_chatView, &ChatPaintView::usernameClicked, this, &ChatWidget::userClicked);

    // Forward drop events from chat view with zone info
    connect(m_chatView, &ChatPaintView::dropReceived, this, &ChatWidget::dropReceived);

    // Chat input area with border
    m_inputContainer = new QWidget(this);
    m_inputContainer->setObjectName("chatInputContainer");
    m_inputContainer->setStyleSheet(
        "#chatInputContainer { "
        "  background-color: #0e0e10; "
        "  border-top: 1px solid #26262c; "
        "}"
    );
    QVBoxLayout* inputLayout = new QVBoxLayout(m_inputContainer);
    inputLayout->setContentsMargins(12, 12, 12, 12);
    inputLayout->addWidget(m_chatInput);
    m_layout->addWidget(m_inputContainer);

    setLayout(m_layout);

    // Connect input signals
    connect(m_chatInput, &ChatInput::messageSubmitted, this, &ChatWidget::onMessageSubmitted);
    connect(m_chatInput, &ChatInput::replySubmitted, this, &ChatWidget::onReplySubmitted);

    updateConnectionStatus();
}

void ChatWidget::setTranslation(const QString& messageId, const QString& translation)
{
    m_chatView->setTranslation(messageId, translation);
}

void ChatWidget::addMessage(const ChatMessage& message)
{
    m_chatView->addMessage(message);
}

void ChatWidget::handleEvent(ChatEventPtr event)
{
    m_chatView->handleEvent(*event);
}

void ChatWidget::setConnectionState(ConnectionState state)
{
    m_connectionState = state;
    updateConnectionStatus();
}

void ChatWidget::setChannelName(const QString& channelName)
{
    m_chatView->setChannelName(channelName);
}

void ChatWidget::setChannelId(const QString& channelId)
{
    m_chatInput->setChannelId(channelId);
}

void ChatWidget::setAccountId(int accountId)
{
    m_chatInput->setAccountId(accountId);
}

void ChatWidget::setPlatform(PlatformType platform)
{
    m_chatInput->setPlatform(platform);
}

void ChatWidget::setChannel(const ChannelKey& channel, const QString& channelName)
{
    m_chatInput->setChannel(channel, channelName);
}

void ChatWidget::refreshMessages(const QList<ChatMessage>& messages)
{
    m_chatView->refreshMessages(messages);
}

void ChatWidget::updateConnectionStatus()
{
    QString baseStyle =
        "padding: 10px 16px; "
        "font-size: 12px; "
        "font-weight: 500; "
        "border-radius: 0;";

    switch (m_connectionState) {
        case ConnectionState::Connected:
            m_connectionLabel->hide();
            // Only enable input if not anonymous
            if (!m_isAnonymous) {
                m_chatInput->setEnabled(true);
            }
            break;
        case ConnectionState::Connecting:
            m_connectionLabel->setText("Connecting to chat...");
            m_connectionLabel->setStyleSheet(
                "background-color: #1f1f23; "
                "color: #adadb8; " + baseStyle
            );
            m_connectionLabel->show();
            m_chatInput->setEnabled(false);
            break;
        case ConnectionState::Reconnecting:
            m_connectionLabel->setText("Reconnecting...");
            m_connectionLabel->setStyleSheet(
                "background-color: #3d2f00; "
                "color: #ffd700; " + baseStyle
            );
            m_connectionLabel->show();
            m_chatInput->setEnabled(false);
            break;
        case ConnectionState::Error:
            m_connectionLabel->setText("Connection failed - check your network");
            m_connectionLabel->setStyleSheet(
                "background-color: #3d1f1f; "
                "color: #ff6b6b; " + baseStyle
            );
            m_connectionLabel->show();
            m_chatInput->setEnabled(false);
            break;
        case ConnectionState::Disconnected:
            m_connectionLabel->setText("Disconnected from chat");
            m_connectionLabel->setStyleSheet(
                "background-color: #1f1f23; "
                "color: #636366; " + baseStyle
            );
            m_connectionLabel->show();
            m_chatInput->setEnabled(false);
            break;
    }
}

void ChatWidget::setReadOnly()
{
    m_inputContainer->hide();
    m_chatView->setCanReply(false);
}

void ChatWidget::setControlsTop(int top)
{
    m_chatView->setControlsTop(top);
}

void ChatWidget::showStatus(const QString& text)
{
    m_connectionLabel->setText(text);
    m_connectionLabel->setVisible(!text.isEmpty());
}

void ChatWidget::onMessageSubmitted(const QString& message)
{
    emit messageSent(message);
}

void ChatWidget::onReplySubmitted(const QString& message, const QString& replyToId)
{
    emit replySent(message, replyToId);
}

void ChatWidget::insertMention(const QString& username)
{
    m_chatInput->insertMention(username);
}

bool ChatWidget::scrollToMessage(const QString& messageId)
{
    return m_chatView->scrollToMessage(messageId);
}

void ChatWidget::setAnonymous(bool anonymous)
{
    m_isAnonymous = anonymous;
    m_chatInput->setAnonymous(anonymous);
}
