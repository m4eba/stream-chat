#include "chat_input.h"
#include "emote_picker.h"
#include "emotes/emote_cache.h"
#include "database/emote_usage_dao.h"
#include <QLabel>
#include <QVBoxLayout>
#include <QRegularExpression>
#include <QIcon>

ChatInput::ChatInput(QWidget* parent)
    : QWidget(parent)
    , m_layout(new QHBoxLayout())
    , m_input(new QLineEdit(this))
    , m_emoteButton(new QPushButton(this))
    , m_sendButton(new QPushButton("Chat", this))
    , m_replyWidget(new QWidget(this))
    , m_replyLabel(new QLabel(this))
    , m_cancelReplyButton(new QPushButton("×", this))
    , m_emotePicker(new EmotePicker(this))
{
    // Main layout
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);

    // Reply widget (hidden by default) - modern styling
    QHBoxLayout* replyLayout = new QHBoxLayout(m_replyWidget);
    replyLayout->setContentsMargins(8, 8, 8, 0);
    m_replyWidget->setStyleSheet(
        "background-color: rgba(145, 71, 255, 0.1); "
        "border-radius: 6px; "
        "border-left: 3px solid #9147ff;"
    );
    m_replyLabel->setStyleSheet(
        "color: #bf94ff; "
        "font-size: 12px; "
        "font-weight: 500; "
        "background: transparent;"
    );
    m_cancelReplyButton->setFixedSize(24, 24);
    m_cancelReplyButton->setStyleSheet(
        "QPushButton { "
        "   border: none; "
        "   color: #adadb8; "
        "   font-size: 16px; "
        "   font-weight: bold; "
        "   background: transparent; "
        "   border-radius: 12px; "
        "} "
        "QPushButton:hover { "
        "   color: #efeff1; "
        "   background-color: rgba(255, 255, 255, 0.1); "
        "}"
    );
    replyLayout->addWidget(m_replyLabel);
    replyLayout->addStretch();
    replyLayout->addWidget(m_cancelReplyButton);
    m_replyWidget->setLayout(replyLayout);
    m_replyWidget->hide();

    connect(m_cancelReplyButton, &QPushButton::clicked, this, &ChatInput::clearReply);

    mainLayout->addWidget(m_replyWidget);

    // Input row
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(8);

    // Modern text input styling
    m_input->setPlaceholderText("Send a message");
    m_input->setMinimumHeight(40);
    m_input->setStyleSheet(
        "QLineEdit { "
        "   background-color: #18181b; "
        "   border: 2px solid #3d3d3d; "
        "   border-radius: 6px; "
        "   padding: 8px 14px; "
        "   color: #efeff1; "
        "   font-size: 14px; "
        "   selection-background-color: #9147ff; "
        "} "
        "QLineEdit:focus { "
        "   border-color: #9147ff; "
        "} "
        "QLineEdit:hover:!focus { "
        "   border-color: #53535f; "
        "} "
        "QLineEdit:disabled { "
        "   background-color: #0e0e10; "
        "   border-color: #26262c; "
        "   color: #53535f; "
        "}"
    );

    // Modern send button
    m_sendButton->setMinimumHeight(40);
    m_sendButton->setMinimumWidth(70);
    m_sendButton->setStyleSheet(
        "QPushButton { "
        "   background-color: #9147ff; "
        "   color: white; "
        "   border: none; "
        "   border-radius: 6px; "
        "   padding: 8px 16px; "
        "   font-weight: 600; "
        "   font-size: 13px; "
        "} "
        "QPushButton:hover { "
        "   background-color: #772ce8; "
        "} "
        "QPushButton:pressed { "
        "   background-color: #5c16c5; "
        "} "
        "QPushButton:disabled { "
        "   background-color: #3d3d3d; "
        "   color: #636366; "
        "}"
    );

    // Emote picker button
    m_emoteButton->setIcon(QIcon(":/icons/smile.svg"));
    m_emoteButton->setIconSize(QSize(24, 24));
    m_emoteButton->setFixedSize(40, 40);
    m_emoteButton->setCursor(Qt::PointingHandCursor);
    m_emoteButton->setToolTip("Emotes");
    m_emoteButton->setStyleSheet(R"(
        QPushButton {
            background-color: transparent;
            border: 2px solid transparent;
            border-radius: 6px;
        }
        QPushButton:hover {
            background-color: rgba(255, 255, 255, 0.1);
            border-color: #3d3d3d;
        }
        QPushButton:pressed {
            background-color: rgba(145, 71, 255, 0.2);
            border-color: #9147ff;
        }
        QPushButton:disabled {
            opacity: 0.5;
        }
    )");

    m_layout->addWidget(m_input, 1);
    m_layout->addWidget(m_emoteButton);
    m_layout->addWidget(m_sendButton);

    QWidget* inputRow = new QWidget(this);
    inputRow->setLayout(m_layout);
    mainLayout->addWidget(inputRow);

    setLayout(mainLayout);

    // Connections
    connect(m_sendButton, &QPushButton::clicked, this, &ChatInput::onSendClicked);
    connect(m_input, &QLineEdit::returnPressed, this, &ChatInput::onReturnPressed);
    connect(m_emoteButton, &QPushButton::clicked, this, &ChatInput::onEmoteButtonClicked);
    connect(m_emotePicker, &EmotePicker::emoteSelected, this, &ChatInput::onEmoteSelected);
    connect(m_emotePicker, &EmotePicker::emoteDoubleClicked, this, [this](const QString& code) {
        onEmoteSelected(code);
        m_input->setFocus();
    });
}

void ChatInput::setEnabled(bool enabled)
{
    m_input->setEnabled(enabled);
    m_emoteButton->setEnabled(enabled);
    m_sendButton->setEnabled(enabled);

    if (!enabled) {
        m_input->setPlaceholderText("Connect to chat to send messages");
    } else {
        m_input->setPlaceholderText("Send a message");
    }
}

void ChatInput::setAnonymous(bool anonymous)
{
    m_input->setEnabled(!anonymous);
    m_emoteButton->setEnabled(!anonymous);
    m_sendButton->setEnabled(!anonymous);

    if (anonymous) {
        m_input->setPlaceholderText("Anonymous connection - log in to chat");
    } else {
        m_input->setPlaceholderText("Send a message");
    }
}

void ChatInput::setChannelId(const QString& channelId)
{
    m_channelId = channelId;
    m_emotePicker->setChannelId(channelId);
}

void ChatInput::setAccountId(int accountId)
{
    m_accountId = accountId;
    m_emotePicker->setAccountId(accountId);
}

void ChatInput::setPlatform(PlatformType platform)
{
    m_emotePicker->setPlatform(platform);
}

void ChatInput::setReplyTo(const QString& messageId, const QString& username)
{
    m_replyToId = messageId;
    m_replyToUsername = username;
    m_replyLabel->setText(QString("Replying to @%1").arg(username));
    m_replyWidget->show();
    m_input->setFocus();
}

void ChatInput::clearReply()
{
    m_replyToId.clear();
    m_replyToUsername.clear();
    m_replyWidget->hide();
    emit replyCancelled();
}

QString ChatInput::text() const
{
    return m_input->text();
}

void ChatInput::clear()
{
    m_input->clear();
    clearReply();
}

void ChatInput::setFocus()
{
    m_input->setFocus();
}

void ChatInput::onSendClicked()
{
    QString message = m_input->text().trimmed();
    if (message.isEmpty()) {
        return;
    }

    // Track emote usage before sending
    trackEmoteUsage(message);

    if (!m_replyToId.isEmpty()) {
        emit replySubmitted(message, m_replyToId);
    } else {
        emit messageSubmitted(message);
    }

    clear();
}

void ChatInput::trackEmoteUsage(const QString& message)
{
    if (m_channelId.isEmpty() || m_accountId == 0) return;

    static EmoteUsageDao* usageDao = new EmoteUsageDao(nullptr);

    // Split message into words and check each for emotes
    QStringList words = message.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);

    for (const QString& word : words) {
        Emote emote = EmoteCache::instance()->findEmote(word, m_channelId);
        if (emote.isValid()) {
            usageDao->recordUsage(emote.code(), emote.id(), emote.provider(), m_channelId, m_accountId);
        }
    }
}

void ChatInput::onReturnPressed()
{
    onSendClicked();
}

void ChatInput::onEmoteButtonClicked()
{
    if (m_emotePicker->isVisible()) {
        m_emotePicker->hide();
        return;
    }

    // Position the picker above the emote button
    QPoint buttonPos = m_emoteButton->mapToGlobal(QPoint(0, 0));
    int pickerX = buttonPos.x() - m_emotePicker->width() + m_emoteButton->width();
    int pickerY = buttonPos.y() - m_emotePicker->height() - 8;

    // Ensure it stays on screen
    if (pickerX < 0) pickerX = 0;
    if (pickerY < 0) {
        // Show below instead
        pickerY = buttonPos.y() + m_emoteButton->height() + 8;
    }

    m_emotePicker->move(pickerX, pickerY);
    m_emotePicker->show();
}

void ChatInput::onEmoteSelected(const QString& emoteCode)
{
    QString currentText = m_input->text();
    int cursorPos = m_input->cursorPosition();

    // Add space before if needed
    QString prefix = "";
    if (cursorPos > 0 && !currentText.isEmpty() && currentText[cursorPos - 1] != ' ') {
        prefix = " ";
    }

    // Insert emote code with trailing space
    QString insertion = prefix + emoteCode + " ";
    m_input->insert(insertion);
    m_input->setFocus();
}
