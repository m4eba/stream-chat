#include "chat_message_widget.h"
#include "emote_widget.h"
#include "user_badge_widget.h"
#include "flow_layout.h"
#include "services/settings_manager.h"
#include <QPainter>
#include <QMenu>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QContextMenuEvent>
#include <QTextDocument>

ChatMessageWidget::ChatMessageWidget(const ChatMessage& message, QWidget* parent)
    : QWidget(parent)
    , m_message(message)
    , m_layout(nullptr)
    , m_isDeleted(message.isDeleted())
    , m_isHighlighted(message.isHighlighted())
{
    buildLayout();
}

void ChatMessageWidget::buildLayout()
{
    // Use a single FlowLayout for everything - timestamp, badges, username, and message
    // This allows natural text flow with wrapping to full width
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 3, 8, 3);
    mainLayout->setSpacing(0);

    setMouseTracking(true);
    setAttribute(Qt::WA_TranslucentBackground);

    QWidget* contentWidget = new QWidget(this);
    contentWidget->setAttribute(Qt::WA_TranslucentBackground);
    FlowLayout* flowLayout = new FlowLayout(contentWidget, 0, 3, 2);

    SettingsManager* settings = SettingsManager::instance();
    int emoteSize = settings->emoteSizePixels();

    // Timestamp
    if (settings->timestampFormat() != TimestampFormat::None) {
        m_timestampLabel = new QLabel(formatTimestamp(), contentWidget);
        m_timestampLabel->setStyleSheet(
            "QLabel { color: #53535f; font-size: 13px; font-weight: 400; background: transparent; }"
        );
        m_timestampLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        flowLayout->addWidget(m_timestampLabel);
    }

    // Badges
    if (settings->showBadges() && !m_message.user().badges().isEmpty()) {
        UserBadgeWidget* badges = new UserBadgeWidget(m_message.user().badges(), 18, contentWidget);
        flowLayout->addWidget(badges);
    }

    // Username
    QString displayName = m_message.user().displayName();
    if (displayName.isEmpty()) {
        displayName = m_message.user().username();
    }

    QColor userColor = m_message.user().color();
    if (!userColor.isValid()) {
        userColor = QColor("#9147ff");
    }
    if (userColor.lightness() < 50) {
        userColor = userColor.lighter(150);
    }

    m_usernameLabel = new QLabel(contentWidget);
    if (m_message.messageType() == MessageType::Action) {
        m_usernameLabel->setText(displayName);
    } else {
        m_usernameLabel->setText(displayName + ":");
    }
    m_usernameLabel->setStyleSheet(
        QString("QLabel { color: %1; font-weight: 600; font-size: 13px; background: transparent; }")
            .arg(userColor.name())
    );
    m_usernameLabel->setCursor(Qt::PointingHandCursor);
    m_usernameLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    connect(m_usernameLabel, &QLabel::linkActivated, this, [this]() {
        emit usernameClicked(m_message.user().username());
    });
    flowLayout->addWidget(m_usernameLabel);

    // Check if message has any emotes
    bool hasEmotes = false;
    for (const MessageFragment& fragment : m_message.fragments()) {
        if (fragment.type == FragmentType::Emote) {
            hasEmotes = true;
            break;
        }
    }

    // Message content
    bool isAction = m_message.messageType() == MessageType::Action;
    QString textColor = isAction ? userColor.name() : "#efeff1";
    QString deletedColor = "#53535f";

    if (!hasEmotes) {
        // No emotes - use a single selectable rich text label for better text selection
        QString html;
        for (const MessageFragment& fragment : m_message.fragments()) {
            switch (fragment.type) {
                case FragmentType::Text: {
                    QString escaped = fragment.text.toHtmlEscaped();
                    escaped.replace("\n", "<br>");
                    if (m_isDeleted) {
                        html += QString("<span style=\"color: %1; text-decoration: line-through;\">%2</span>")
                            .arg(deletedColor, escaped);
                    } else {
                        html += QString("<span style=\"color: %1;\">%2</span>")
                            .arg(textColor, escaped);
                    }
                    break;
                }
                case FragmentType::Mention: {
                    html += QString(" <span style=\"color: #bf94ff; font-weight: 600; "
                                   "background-color: rgba(191, 148, 255, 0.15); "
                                   "border-radius: 3px; padding: 1px 3px;\">@%1</span> ")
                        .arg(fragment.text.toHtmlEscaped());
                    break;
                }
                case FragmentType::Link: {
                    html += QString(" <a href=\"%1\" style=\"color: #00b5f7; text-decoration: none;\">%1</a> ")
                        .arg(fragment.url.toHtmlEscaped());
                    break;
                }
                default:
                    break;
            }
        }

        QLabel* messageLabel = new QLabel(contentWidget);
        messageLabel->setTextFormat(Qt::RichText);
        messageLabel->setText(html);
        messageLabel->setWordWrap(false);  // FlowLayout handles wrapping
        messageLabel->setOpenExternalLinks(true);
        messageLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
        messageLabel->setStyleSheet("QLabel { font-size: 13px; background: transparent; }");
        flowLayout->addWidget(messageLabel);
    } else {
        // Has emotes - use word-by-word approach with flow layout
        for (const MessageFragment& fragment : m_message.fragments()) {
            switch (fragment.type) {
                case FragmentType::Text: {
                    QStringList words = fragment.text.split(' ', Qt::SkipEmptyParts);
                    for (const QString& word : words) {
                        QLabel* label = new QLabel(word, contentWidget);
                        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
                        if (m_isDeleted) {
                            label->setStyleSheet(
                                QString("QLabel { color: %1; text-decoration: line-through; "
                                       "font-size: 13px; background: transparent; }").arg(deletedColor));
                        } else {
                            label->setStyleSheet(
                                QString("QLabel { color: %1; font-size: 13px; background: transparent; }")
                                    .arg(textColor));
                        }
                        flowLayout->addWidget(label);
                    }
                    break;
                }
                case FragmentType::Mention: {
                    QLabel* label = new QLabel("@" + fragment.text, contentWidget);
                    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
                    label->setStyleSheet(
                        "QLabel { color: #bf94ff; font-weight: 600; font-size: 13px; "
                        "background-color: rgba(191, 148, 255, 0.15); "
                        "border-radius: 3px; padding: 1px 3px; }");
                    label->setCursor(Qt::PointingHandCursor);
                    flowLayout->addWidget(label);
                    break;
                }
                case FragmentType::Link: {
                    QLabel* label = new QLabel(QString("<a href=\"%1\" style=\"color: #00b5f7; "
                        "text-decoration: none;\">%1</a>").arg(fragment.url.toHtmlEscaped()), contentWidget);
                    label->setTextFormat(Qt::RichText);
                    label->setOpenExternalLinks(true);
                    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
                    label->setStyleSheet("QLabel { font-size: 13px; background: transparent; }");
                    flowLayout->addWidget(label);
                    break;
                }
                case FragmentType::Emote: {
                    EmoteWidget* emote = new EmoteWidget(fragment.emote, emoteSize, contentWidget);
                    flowLayout->addWidget(emote);
                    break;
                }
            }
        }
    }

    contentWidget->setLayout(flowLayout);
    m_contentWidget = contentWidget;
    mainLayout->addWidget(m_contentWidget);
    setLayout(mainLayout);
}

QWidget* ChatMessageWidget::createContentWidget()
{
    SettingsManager* settings = SettingsManager::instance();
    int emoteSize = settings->emoteSizePixels();

    QColor userColor = m_message.user().color();
    if (!userColor.isValid()) {
        userColor = QColor("#9147ff");
    }
    if (userColor.lightness() < 50) {
        userColor = userColor.lighter(150);
    }

    bool isAction = m_message.messageType() == MessageType::Action;
    QString textColor = isAction ? userColor.name() : "#efeff1";
    QString deletedColor = "#53535f";

    // Check if we have any emotes - if not, we can use a single rich text label
    bool hasEmotes = false;
    for (const MessageFragment& fragment : m_message.fragments()) {
        if (fragment.type == FragmentType::Emote) {
            hasEmotes = true;
            break;
        }
    }

    if (!hasEmotes) {
        // Build rich text with inline links and mentions
        QString html;
        for (const MessageFragment& fragment : m_message.fragments()) {
            switch (fragment.type) {
                case FragmentType::Text: {
                    QString escaped = fragment.text.toHtmlEscaped();
                    escaped.replace("\n", "<br>");
                    if (m_isDeleted) {
                        html += QString("<span style=\"color: %1; text-decoration: line-through;\">%2</span>")
                            .arg(deletedColor, escaped);
                    } else {
                        html += QString("<span style=\"color: %1;\">%2</span>")
                            .arg(textColor, escaped);
                    }
                    break;
                }
                case FragmentType::Mention: {
                    html += QString(" <span style=\"color: #bf94ff; font-weight: 600; "
                                   "background-color: rgba(191, 148, 255, 0.15); "
                                   "border-radius: 3px; padding: 1px 3px;\">@%1</span> ")
                        .arg(fragment.text.toHtmlEscaped());
                    break;
                }
                case FragmentType::Link: {
                    html += QString(" <a href=\"%1\" style=\"color: #00b5f7; text-decoration: none;\">%1</a> ")
                        .arg(fragment.url.toHtmlEscaped());
                    break;
                }
                default:
                    break;
            }
        }

        QLabel* label = new QLabel(this);
        label->setTextFormat(Qt::RichText);
        label->setText(html);
        label->setWordWrap(true);
        label->setOpenExternalLinks(true);
        label->setStyleSheet("QLabel { font-size: 13px; background: transparent; }");
        return label;
    }

    // Simple FlowLayout approach - performant with direct widgets
    QWidget* widget = new QWidget(this);
    widget->setAttribute(Qt::WA_TranslucentBackground);
    FlowLayout* layout = new FlowLayout(widget, 0, 3, 2);

    for (const MessageFragment& fragment : m_message.fragments()) {
        switch (fragment.type) {
            case FragmentType::Text: {
                QStringList words = fragment.text.split(' ', Qt::SkipEmptyParts);
                for (const QString& word : words) {
                    QLabel* label = new QLabel(word, widget);
                    if (m_isDeleted) {
                        label->setStyleSheet(
                            QString("QLabel { color: %1; text-decoration: line-through; "
                                   "font-size: 13px; background: transparent; }").arg(deletedColor));
                    } else {
                        label->setStyleSheet(
                            QString("QLabel { color: %1; font-size: 13px; background: transparent; }")
                                .arg(textColor));
                    }
                    layout->addWidget(label);
                }
                break;
            }
            case FragmentType::Mention: {
                QLabel* label = new QLabel("@" + fragment.text, widget);
                label->setStyleSheet(
                    "QLabel { color: #bf94ff; font-weight: 600; font-size: 13px; "
                    "background-color: rgba(191, 148, 255, 0.15); "
                    "border-radius: 3px; padding: 1px 3px; }");
                label->setCursor(Qt::PointingHandCursor);
                layout->addWidget(label);
                break;
            }
            case FragmentType::Link: {
                QLabel* label = new QLabel(QString("<a href=\"%1\" style=\"color: #00b5f7; "
                    "text-decoration: none;\">%1</a>").arg(fragment.url.toHtmlEscaped()), widget);
                label->setTextFormat(Qt::RichText);
                label->setOpenExternalLinks(true);
                label->setStyleSheet("QLabel { font-size: 13px; background: transparent; }");
                layout->addWidget(label);
                break;
            }
            case FragmentType::Emote: {
                EmoteWidget* emote = new EmoteWidget(fragment.emote, emoteSize, widget);
                // Shift emote up to center with text (text is ~18px, emote is larger)
                int offset = (emoteSize - 18) / 2;
                emote->setStyleSheet(QString("margin-top: -%1px;").arg(offset));
                layout->addWidget(emote);
                break;
            }
        }
    }

    widget->setLayout(layout);
    return widget;
}

QString ChatMessageWidget::formatTimestamp() const
{
    SettingsManager* settings = SettingsManager::instance();
    QDateTime timestamp = m_message.timestamp();

    switch (settings->timestampFormat()) {
        case TimestampFormat::Time12h:
            return timestamp.toString("h:mm AP");
        case TimestampFormat::Time24h:
            return timestamp.toString("HH:mm");
        case TimestampFormat::Relative: {
            qint64 secs = timestamp.secsTo(QDateTime::currentDateTime());
            if (secs < 60) return QString("%1s").arg(secs);
            if (secs < 3600) return QString("%1m").arg(secs / 60);
            if (secs < 86400) return QString("%1h").arg(secs / 3600);
            return QString("%1d").arg(secs / 86400);
        }
        default:
            return QString();
    }
}

void ChatMessageWidget::setDeleted(bool deleted)
{
    m_isDeleted = deleted;
    if (deleted && !SettingsManager::instance()->showDeletedMessages()) {
        hide();
    }
    update();
}

void ChatMessageWidget::paintEvent(QPaintEvent* event)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Highlighted messages (mentions)
    if (m_isHighlighted) {
        painter.fillRect(QRect(0, 0, 3, height()), QColor("#9147ff"));
        painter.fillRect(rect(), QColor(145, 71, 255, 20));
    }

    // Special event messages (subs, raids)
    if (m_message.messageType() == MessageType::Subscription) {
        painter.fillRect(QRect(0, 0, 3, height()), QColor("#9147ff"));
        painter.fillRect(rect(), QColor(145, 71, 255, 15));
    } else if (m_message.messageType() == MessageType::Raid) {
        painter.fillRect(QRect(0, 0, 3, height()), QColor("#ff6b6b"));
        painter.fillRect(rect(), QColor(255, 107, 107, 15));
    }

    QWidget::paintEvent(event);
}

void ChatMessageWidget::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
}

void ChatMessageWidget::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
}

void ChatMessageWidget::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);

    QAction* copyAction = menu.addAction("Copy Message");
    connect(copyAction, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(m_message.rawContent());
    });

    QAction* replyAction = menu.addAction("Reply");
    connect(replyAction, &QAction::triggered, this, [this]() {
        emit replyClicked(m_message.id(), m_message.user().username());
    });

    menu.addSeparator();

    QAction* copyUsernameAction = menu.addAction("Copy Username");
    connect(copyUsernameAction, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(m_message.user().username());
    });

    menu.exec(event->globalPos());
}
