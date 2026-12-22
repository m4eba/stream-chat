#include "chat_paint_view.h"
#include "ui/app_menu.h"
#include "ui/split/view_drag.h"
#include "message_layout.h"
#include "message_layout_element.h"
#include "core/color_utils.h"
#include "services/image_cache.h"
#include "services/badge_cache.h"
#include "services/settings_manager.h"
#include <QPainter>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QMovie>
#include <QScrollBar>
#include <QPushButton>
#include <QHBoxLayout>
#include <algorithm>

ChatPaintView::ChatPaintView(QWidget* parent)
    : QWidget(parent)
    , m_scrollBar(new QScrollBar(Qt::Vertical, this))
    , m_resumeButton(new QPushButton(this))
    , m_animationTimer(new QTimer(this))
    , m_batchTimer(new QTimer(this))
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAcceptDrops(true);

    // Setup scroll bar
    m_scrollBar->setVisible(false);
    connect(m_scrollBar, &QScrollBar::valueChanged,
            this, &ChatPaintView::onScrollValueChanged);

    // Setup resume button
    m_resumeButton->setVisible(false);
    m_resumeButton->setFocusPolicy(Qt::NoFocus);
    m_resumeButton->setCursor(Qt::PointingHandCursor);
    m_resumeButton->setStyleSheet(
        "QPushButton { background-color: #26262c; color: #efeff1; border: 1px solid #9147ff; "
        "border-radius: 14px; padding: 0 14px; font-size: 12px; font-weight: 500; }"
        "QPushButton:hover { background-color: #9147ff; }"
    );
    connect(m_resumeButton, &QPushButton::clicked,
            this, &ChatPaintView::scrollToBottom);

    // Animation timer for animated emotes (20 FPS - sufficient for most GIFs)
    m_animationTimer->setInterval(50);
    connect(m_animationTimer, &QTimer::timeout,
            this, &ChatPaintView::onAnimationFrame);

    // Batch timer for coalescing message additions
    m_batchTimer->setInterval(BATCH_INTERVAL_MS);
    m_batchTimer->setSingleShot(true);
    connect(m_batchTimer, &QTimer::timeout,
            this, &ChatPaintView::processPendingMessages);

    // Connect to image cache for async image loading
    connect(ImageCache::instance(), &ImageCache::imageLoaded,
            this, &ChatPaintView::onImageLoaded);
    connect(ImageCache::instance(), &ImageCache::animationLoaded,
            this, &ChatPaintView::onAnimationLoaded);

    // Connect to badge cache for when badges load after messages arrive
    connect(BadgeCache::instance(), &BadgeCache::globalBadgesLoaded,
            this, &ChatPaintView::onBadgesLoaded);
    connect(BadgeCache::instance(), &BadgeCache::channelBadgesLoaded,
            this, &ChatPaintView::onBadgesLoaded);

    // Load settings
    SettingsManager* settings = SettingsManager::instance();
    m_emoteSize = settings->emoteSizePixels();
    m_fontSize = settings->chatFontSize();
    m_showTimestamps = (settings->timestampFormat() != TimestampFormat::None);
    m_showBadges = settings->showBadges();
    m_messageLimit = settings->messageHistoryLimit();

    // Connect to settings changes
    connect(settings, &SettingsManager::emoteSizeChanged, this, [this](EmoteSize) {
        setEmoteSize(SettingsManager::instance()->emoteSizePixels());
    });
    connect(settings, &SettingsManager::fontSizeChanged, this, [this](int size) {
        setFontSize(size);
    });
    connect(settings, &SettingsManager::timestampFormatChanged, this, [this](TimestampFormat format) {
        setShowTimestamps(format != TimestampFormat::None);
    });
    connect(settings, &SettingsManager::settingsChanged, this, [this]() {
        SettingsManager* s = SettingsManager::instance();
        setShowBadges(s->showBadges());
        setMessageLimit(s->messageHistoryLimit());
    });
}

ChatPaintView::~ChatPaintView()
{
    clearMessages();
}

void ChatPaintView::addMessage(const ChatMessage& message)
{
    // Queue the message for batched processing
    m_pendingMessages.append(message);

    // Start batch timer if not already running
    if (!m_batchTimer->isActive()) {
        m_batchTimer->start();
    }
}

void ChatPaintView::processPendingMessages()
{
    if (m_pendingMessages.isEmpty()) {
        return;
    }

    int contentWidth = width() - m_scrollBar->width();

    // Process all pending messages in one batch
    for (const ChatMessage& message : m_pendingMessages) {
        auto* layout = new MessageLayout(message);
        layout->layout(contentWidth, m_emoteSize, m_fontSize, m_showTimestamps, m_showBadges);

        m_messages.append(layout);
        m_messageMap.insert(message.id(), layout);
        m_totalHeight += layout->height();
    }

    if (!m_autoScroll) {
        m_newWhilePaused += m_pendingMessages.size();
    }
    m_pendingMessages.clear();

    enforceMessageLimit();
    updateScrollBar();

    // Update animations once for all new messages
    updateAnimations();

    scheduleUpdate();
    emit messagesChanged();
}

void ChatPaintView::scheduleUpdate()
{
    if (!m_updatePending) {
        m_updatePending = true;
        QMetaObject::invokeMethod(this, [this]() {
            m_updatePending = false;
            update();
        }, Qt::QueuedConnection);
    }
}

void ChatPaintView::deleteMessage(const QString& messageId)
{
    if (m_messageMap.contains(messageId)) {
        MessageLayout* layout = m_messageMap.value(messageId);
        layout->setDeleted(true);
        update();
    }
}

void ChatPaintView::setTranslation(const QString& messageId, const QString& translation)
{
    for (ChatMessage& message : m_pendingMessages)
        if (message.id() == messageId) message.setTranslation(translation);

    MessageLayout* layout = m_messageMap.value(messageId);
    if (!layout) return;

    const ScrollAnchor anchor = topAnchor();
    m_totalHeight -= layout->height();
    layout->setTranslation(translation);
    layout->layout(width() - m_scrollBar->width(), m_emoteSize, m_fontSize, m_showTimestamps, m_showBadges);
    m_totalHeight += layout->height();
    restoreAnchor(anchor);

    updateScrollBar();
    updateAnimations();
    scheduleUpdate();
}

void ChatPaintView::clearMessages()
{
    m_batchTimer->stop();
    m_pendingMessages.clear();
    m_selection.clear();
    m_messageMap.clear();
    qDeleteAll(m_messages);
    m_messages.clear();
    m_totalHeight = 0;

    // Stop all active movie animations
    for (const QString& urlKey : m_activeAnimationUrls) {
        QMovie* movie = ImageCache::instance()->getAnimation(QUrl(urlKey));
        if (movie && movie->state() == QMovie::Running) {
            movie->stop();
        }
    }
    m_activeAnimationUrls.clear();
    m_lastFrameNumbers.clear();

    // Stop animation timer
    if (m_animationTimer->isActive()) {
        m_animationTimer->stop();
    }

    updateScrollBar();
    update();
    emit messagesChanged();
}

void ChatPaintView::refreshMessages(const QList<ChatMessage>& messages, const QString& keepId)
{
    const ScrollAnchor anchor = topAnchor();
    const int keptIndex = keepId.isEmpty() ? -1 : findMessageIndex(keepId);
    int keptY = -m_scrollOffset;
    for (int i = 0; i < keptIndex; ++i) keptY += m_messages[i]->height();

    // Stop all active movie animations before clearing
    for (const QString& urlKey : m_activeAnimationUrls) {
        QMovie* movie = ImageCache::instance()->getAnimation(QUrl(urlKey));
        if (movie && movie->state() == QMovie::Running) {
            movie->stop();
        }
    }
    m_activeAnimationUrls.clear();
    m_lastFrameNumbers.clear();

    // The waiting messages are in the new list too
    m_batchTimer->stop();
    m_pendingMessages.clear();

    // Clear existing messages
    m_messageMap.clear();
    qDeleteAll(m_messages);
    m_messages.clear();
    m_totalHeight = 0;

    // Re-add all messages with estimated heights (lazy layout)
    // Actual layout will be calculated when messages become visible
    for (const ChatMessage& message : messages) {
        auto* layout = new MessageLayout(message);
        int estimatedHeight = MessageLayout::estimateHeight(message, m_emoteSize, m_fontSize);
        layout->setEstimatedHeight(estimatedHeight);

        m_messages.append(layout);
        m_messageMap.insert(message.id(), layout);
        m_totalHeight += estimatedHeight;
    }

    if (const int index = keptIndex < 0 ? -1 : findMessageIndex(keepId); index >= 0) {
        placeMessage(index, keptY);
    } else {
        restoreAnchor(anchor);
        updateScrollBar();
    }
    update();
    emit messagesChanged();
}

void ChatPaintView::handleEvent(const ChatEvent& event)
{
    switch (event.type()) {
        case ChatEventType::MessageDeleted: {
            const auto* deleteEvent = dynamic_cast<const MessageDeletedEvent*>(&event);
            if (deleteEvent) {
                deleteMessage(deleteEvent->messageId());
            }
            break;
        }
        case ChatEventType::ChatCleared:
            clearMessages();
            break;
        default:
            break;
    }
}

void ChatPaintView::setMessageLimit(int limit)
{
    m_messageLimit = limit;
    enforceMessageLimit();
    updateScrollBar();
    update();
}

void ChatPaintView::setEmoteSize(int size)
{
    if (m_emoteSize != size) {
        m_emoteSize = size;
        relayoutAllMessages();
    }
}

void ChatPaintView::setFontSize(int size)
{
    if (m_fontSize != size) {
        m_fontSize = size;
        relayoutAllMessages();
    }
}

void ChatPaintView::setShowTimestamps(bool show)
{
    if (m_showTimestamps != show) {
        m_showTimestamps = show;
        relayoutAllMessages();
    }
}

void ChatPaintView::setShowBadges(bool show)
{
    if (m_showBadges != show) {
        m_showBadges = show;
        relayoutAllMessages();
    }
}

void ChatPaintView::scrollToBottom()
{
    m_autoScroll = true;
    updateScrollBar();
    update();
}

bool ChatPaintView::isAtBottom() const
{
    return m_scrollOffset >= m_totalHeight - height() - 50;
}

void ChatPaintView::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // Background
    painter.fillRect(rect(), ColorUtils::CHAT_BACKGROUND);

    int contentWidth = width() - (m_scrollBar->isVisible() ? m_scrollBar->width() : 0);

    // Virtual scrolling - only paint visible messages
    int y = -m_scrollOffset;
    int viewHeight = height();

    bool heightChanged = false;
    // A running timer finds new animations by itself
    bool hasAnimation = m_animationTimer->isActive();

    for (int i = 0; i < m_messages.size(); i++) {
        MessageLayout* layout = m_messages[i];

        // Skip messages above viewport
        if (y + layout->height() < 0) {
            y += layout->height();
            continue;
        }

        // Stop if past viewport
        if (y > viewHeight) {
            break;
        }

        // Lazy layout: calculate layout for visible messages on-demand
        if (layout->needsLayout()) {
            int estimatedHeight = layout->height();
            layout->layout(contentWidth, m_emoteSize, m_fontSize, m_showTimestamps, m_showBadges);
            int actualHeight = layout->height();

            // Adjust total height for the difference
            if (actualHeight != estimatedHeight) {
                int heightDelta = actualHeight - estimatedHeight;
                m_totalHeight += heightDelta;
                // Grow/shrink upwards if the top is cut off, so the text below stays put
                if (y < 0) {
                    y -= heightDelta;
                    m_scrollOffset += heightDelta;
                }
                heightChanged = true;
            }
        }

        // Calculate selection for this message
        int selStart = 0;
        int selEnd = 0;

        if (m_selection.isValid()) {
            int startIdx = findMessageIndex(m_selection.messageStartId);
            int endIdx = findMessageIndex(m_selection.messageEndId);

            if (startIdx >= 0 && endIdx >= 0 && i >= startIdx && i <= endIdx) {
                if (i == startIdx && i == endIdx) {
                    // Selection within single message
                    selStart = qMin(m_selection.charStartIndex, m_selection.charEndIndex);
                    selEnd = qMax(m_selection.charStartIndex, m_selection.charEndIndex);
                } else if (i == startIdx) {
                    // Start message
                    selStart = m_selection.charStartIndex;
                    selEnd = layout->totalSelectionCount();
                } else if (i == endIdx) {
                    // End message
                    selStart = 0;
                    selEnd = m_selection.charEndIndex;
                } else {
                    // Middle message - fully selected
                    selStart = 0;
                    selEnd = layout->totalSelectionCount();
                }
            }
        }

        if (m_expandedIds.contains(layout->messageId()))
            painter.fillRect(0, y, contentWidth, layout->height(), QColor(145, 71, 255, 40));
        if (!m_foundText.isEmpty()) {
            const bool isCurrent = layout->messageId() == m_foundId;
            if (isCurrent) painter.fillRect(0, y, contentWidth, layout->height(), QColor(255, 170, 40, 45));
            for (const QRect& found : layout->findText(m_foundText))
                painter.fillRect(found.translated(0, y), isCurrent ? QColor(255, 150, 30, 170) : QColor(255, 210, 60, 85));
        }
        painter.setOpacity(m_contextIds.contains(layout->messageId()) ? 0.55 : 1.0);
        layout->paint(painter, y, selStart, selEnd);
        painter.setOpacity(1.0);
        if (layout->messageId() == m_markedMessageId)
            painter.fillRect(0, y, contentWidth, layout->height(), QColor(145, 71, 255, 70));
        if (!hasAnimation) {
            const auto emotes = layout->emoteElements();
            hasAnimation = std::any_of(emotes.begin(), emotes.end(), [](MessageLayoutElement* element) {
                auto* emote = dynamic_cast<EmoteLayoutElement*>(element);
                return emote && emote->isAnimated();
            });
        }
        y += layout->height();
    }

    // Start animations that scrolled into view. A running chat also does this for every new
    // message, but a static list has none.
    if (hasAnimation && !m_animationTimer->isActive())
        QMetaObject::invokeMethod(this, &ChatPaintView::updateAnimations, Qt::QueuedConnection);

    // Update scrollbar and scroll position if heights changed during lazy layout
    if (heightChanged) {
        updateScrollBar();
        update();
    }

    // Draw scroll bar area background if visible
    if (m_scrollBar->isVisible()) {
        painter.fillRect(contentWidth, 0, m_scrollBar->width(), height(), QColor("#0e0e10"));
    }

    // Draw drop zone indicator - full half-zones for cleaner look
    if (m_currentDropZone != DropZone::None) {
        int w = width();
        int h = height();

        QRect zoneRect;
        switch (m_currentDropZone) {
            case DropZone::Left:
                zoneRect = QRect(0, 0, w / 2, h);
                break;
            case DropZone::Right:
                zoneRect = QRect(w / 2, 0, w / 2, h);
                break;
            case DropZone::Top:
                zoneRect = QRect(0, 0, w, h / 2);
                break;
            case DropZone::Bottom:
                zoneRect = QRect(0, h / 2, w, h / 2);
                break;
            case DropZone::Center:
                zoneRect = rect();
                break;
            default:
                break;
        }

        if (!zoneRect.isEmpty()) {
            QColor highlightColor(100, 149, 237, 120);
            painter.fillRect(zoneRect, highlightColor);
            painter.setPen(QPen(QColor(100, 149, 237), 2));
            painter.drawRect(zoneRect.adjusted(1, 1, -1, -1));
        }
    }
}

void ChatPaintView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    // Position scroll bar
    m_scrollBar->setGeometry(width() - 12, 0, 12, height());

    // Re-layout all messages for new width
    relayoutAllMessages();
}

void ChatPaintView::wheelEvent(QWheelEvent* event)
{
    scrollByUser(m_scrollOffset - event->angleDelta().y() / 2);
}

void ChatPaintView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_isSelecting = true;
        m_selectionStartPoint = event->pos();

        auto [msgIndex, localY] = hitTest(event->pos());
        if (msgIndex >= 0 && msgIndex < m_messages.size()) {
            MessageLayout* layout = m_messages[msgIndex];
            int charIndex = layout->getSelectionIndex(event->pos().x(), localY);

            m_selectionAnchorMessageId = layout->messageId();
            m_selectionAnchorChar = charIndex;

            m_selection.messageStartId = layout->messageId();
            m_selection.messageEndId = layout->messageId();
            m_selection.charStartIndex = charIndex;
            m_selection.charEndIndex = charIndex;
        } else {
            m_selection.clear();
        }

        update();
    }

    QWidget::mousePressEvent(event);
}

void ChatPaintView::mouseMoveEvent(QMouseEvent* event)
{
    m_mousePosition = event->pos();
    updateContextButton();

    // Update hover state
    auto [msgIndex, localY] = hitTest(event->pos());
    bool needsUpdate = false;

    if (msgIndex != m_hoverMessageIndex) {
        m_hoverMessageIndex = msgIndex;
        m_hoverElement = nullptr;
        needsUpdate = true;
    }

    if (msgIndex >= 0 && msgIndex < m_messages.size()) {
        MessageLayout* layout = m_messages[msgIndex];
        MessageLayoutElement* element = layout->elementAt(event->pos().x(), localY);

        if (element != m_hoverElement) {
            m_hoverElement = element;
            needsUpdate = true;

            // Update cursor
            if (element && element->hasLink()) {
                setCursor(Qt::PointingHandCursor);
            } else if (m_messagesClickable || !userOfElement(layout, element).isEmpty()) {
                setCursor(Qt::PointingHandCursor);
            } else {
                setCursor(Qt::IBeamCursor);
            }

            // Update tooltip
            if (element) {
                setToolTip(element->getTooltip());
            } else {
                setToolTip(QString());
            }
        }
    }

    // Handle selection drag
    if (m_isSelecting && (event->buttons() & Qt::LeftButton)) {
        updateSelection(event->pos());
        needsUpdate = true;
    }

    if (needsUpdate) {
        update();
    }
}

void ChatPaintView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_isSelecting) {
            updateSelection(event->pos());
            m_isSelecting = false;

            // Check if this was a click (no drag)
            if ((event->pos() - m_selectionStartPoint).manhattanLength() < 5) {
                // Handle click on element
                auto [msgIndex, localY] = hitTest(event->pos());
                if (msgIndex >= 0 && msgIndex < m_messages.size()) {
                    MessageLayout* layout = m_messages[msgIndex];
                    MessageLayoutElement* element = layout->elementAt(event->pos().x(), localY);

                    const QString user = userOfElement(layout, element);
                    const QString messageId = layout->messageId();
                    if (element && element->hasLink()) {
                        QDesktopServices::openUrl(QUrl(element->getLink()));
                    } else if (!user.isEmpty()) {
                        emit usernameClicked(user, event->globalPosition().toPoint());
                    } else if (m_messagesClickable && localY < layout->height()) {
                        emit messageClicked(messageId);
                    }
                }

                m_selection.clear();
            }

            update();
        }
    }

    QWidget::mouseReleaseEvent(event);
}

void ChatPaintView::mouseDoubleClickEvent(QMouseEvent* event)
{
    // Double-click selects word
    auto [msgIndex, localY] = hitTest(event->pos());
    if (msgIndex >= 0 && msgIndex < m_messages.size()) {
        MessageLayout* layout = m_messages[msgIndex];
        MessageLayoutElement* element = layout->elementAt(event->pos().x(), localY);

        if (element && element->isSelectable()) {
            m_selection.messageStartId = layout->messageId();
            m_selection.messageEndId = layout->messageId();
            m_selection.charStartIndex = element->selectionStart();
            m_selection.charEndIndex = element->selectionStart() + element->selectionCount();
            update();
        }
    }
}

void ChatPaintView::keyPressEvent(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Copy)) {
        copySelection();
        return;
    }

    if (event->matches(QKeySequence::SelectAll)) {
        if (!m_messages.isEmpty()) {
            m_selection.messageStartId = m_messages.first()->messageId();
            m_selection.messageEndId = m_messages.last()->messageId();
            m_selection.charStartIndex = 0;
            m_selection.charEndIndex = m_messages.last()->totalSelectionCount();
            update();
        }
        return;
    }

    // Page up/down
    if (event->key() == Qt::Key_PageUp) {
        scrollByUser(m_scrollOffset - height());
        return;
    }

    if (event->key() == Qt::Key_PageDown) {
        scrollByUser(m_scrollOffset + height());
        return;
    }

    // Home/End
    if (event->key() == Qt::Key_Home) {
        scrollByUser(0);
        return;
    }

    if (event->key() == Qt::Key_End) {
        scrollToBottom();
        return;
    }

    QWidget::keyPressEvent(event);
}

void ChatPaintView::contextMenuEvent(QContextMenuEvent* event)
{
    AppMenu menu(this);

    // Get message at position
    auto [msgIndex, localY] = hitTest(event->pos());
    MessageLayout* layout = nullptr;
    if (msgIndex >= 0 && msgIndex < m_messages.size()) {
        layout = m_messages[msgIndex];
    }

    // Copy selection
    if (m_selection.isValid()) {
        QAction* copyAction = menu.addAction("Copy Selection");
        connect(copyAction, &QAction::triggered, this, &ChatPaintView::copySelection);
    }

    // Copy message
    if (layout) {
        QAction* copyMsgAction = menu.addAction("Copy Message");
        connect(copyMsgAction, &QAction::triggered, this, [layout]() {
            QString text = layout->message().rawContent();
            QApplication::clipboard()->setText(text);
        });

        // Reply
        if (m_canReply && !m_staticList && !m_messagesClickable) {
            QAction* replyAction = menu.addAction("Reply");
            connect(replyAction, &QAction::triggered, this, [this, layout]() {
                emit replyClicked(layout->messageId(), layout->message().user().username());
            });
        }

        menu.addSeparator();

        // Copy username
        QAction* copyUserAction = menu.addAction("Copy Username");
        connect(copyUserAction, &QAction::triggered, this, [layout]() {
            QApplication::clipboard()->setText(layout->message().user().username());
        });
    }

    menu.exec(event->globalPos());
}

void ChatPaintView::leaveEvent(QEvent* event)
{
    m_mousePosition = {-1, -1};
    updateContextButton();
    m_hoverMessageIndex = -1;
    m_hoverElement = nullptr;
    setCursor(Qt::ArrowCursor);
    setToolTip(QString());
    QWidget::leaveEvent(event);
}

void ChatPaintView::onScrollValueChanged(int value)
{
    // Only user input gets here: updateScrollBar() blocks the signal
    scrollByUser(value);
}

void ChatPaintView::scrollByUser(int target)
{
    const int previous = m_scrollOffset;
    m_scrollOffset = qBound(0, target, maxScrollOffset());

    if (m_scrollOffset < previous) {
        m_autoScroll = false;
    } else if (target > previous) {
        m_autoScroll = isAtBottom();
    }

    updateScrollBar();
    update();
}

ChatPaintView::ScrollAnchor ChatPaintView::topAnchor() const
{
    int top = 0;
    for (const MessageLayout* layout : m_messages) {
        if (top + layout->height() > m_scrollOffset) {
            return {layout->messageId(), m_scrollOffset - top};
        }
        top += layout->height();
    }
    return {};
}

void ChatPaintView::restoreAnchor(const ScrollAnchor& anchor)
{
    if (m_autoScroll) {
        return;  // updateScrollBar() moves to the bottom
    }

    int top = 0;
    for (MessageLayout* layout : m_messages) {
        if (layout->messageId() == anchor.messageId) {
            // The offset only makes sense against the real height, not an estimate
            layoutNow(layout);
            m_scrollOffset = top + qMin(anchor.offset, layout->height() - 1);
            return;
        }
        top += layout->height();
    }
    m_scrollOffset = 0;  // Anchor message is gone, the oldest one is the closest
}

void ChatPaintView::layoutNow(MessageLayout* layout)
{
    m_totalHeight -= layout->height();
    layout->layout(width() - m_scrollBar->width(), m_emoteSize, m_fontSize, m_showTimestamps, m_showBadges);
    m_totalHeight += layout->height();
}

bool ChatPaintView::scrollToMessage(const QString& messageId)
{
    processPendingMessages();
    const int target = findMessageIndex(messageId);
    if (target < 0) return false;

    placeMessage(target, height() / 3);
    m_markedMessageId = messageId;
    QTimer::singleShot(1500, this, [this, messageId]() {
        if (m_markedMessageId == messageId) m_markedMessageId.clear();
        update();
    });
    update();
    return true;
}

QList<ChatPaintView::FoundMessage> ChatPaintView::findMessages(const QString& text) const
{
    QList<FoundMessage> found;
    if (text.isEmpty()) return found;
    int y = -m_scrollOffset;
    for (const MessageLayout* layout : m_messages) {
        if (layout->contains(text)) found.append({layout->messageId(), y});
        y += layout->height();
    }
    return found;
}

void ChatPaintView::setFound(const QString& text, const QString& currentId)
{
    m_foundText = text;
    m_foundId = currentId;
    update();
}

void ChatPaintView::setControlsTop(int top)
{
    if (top == m_controlsTop) return;
    m_controlsTop = top;
    emit controlsTopChanged();
}

void ChatPaintView::bringIntoView(const QString& messageId, int top)
{
    const int index = findMessageIndex(messageId);
    if (index < 0) return;
    int y = -m_scrollOffset;
    for (int i = 0; i < index; ++i) y += m_messages[i]->height();
    const bool isVisible = y >= top && y + m_messages[index]->height() <= height();
    // The topmost messages can't go any lower
    if (isVisible || (y >= 0 && y < top && m_scrollOffset == 0)) return;
    placeMessage(index, qMax(top, height() / 3));
    update();
}

void ChatPaintView::placeMessage(int target, int y)
{
    // Everything that will be in view needs its real height, or the message lands off target
    int heightAbove = 0;
    for (int i = target - 1; i >= 0 && heightAbove < y; --i) {
        if (m_messages[i]->needsLayout()) layoutNow(m_messages[i]);
        heightAbove += m_messages[i]->height();
    }
    int heightBelow = 0;
    for (int i = target; i < m_messages.size() && heightBelow < height(); ++i) {
        if (m_messages[i]->needsLayout()) layoutNow(m_messages[i]);
        heightBelow += m_messages[i]->height();
    }

    int top = 0;
    for (int i = 0; i < target; ++i) top += m_messages[i]->height();
    m_scrollOffset = qBound(0, top - y, maxScrollOffset());
    m_autoScroll = m_scrollOffset == maxScrollOffset();
    updateScrollBar();
}

void ChatPaintView::enableContextButton()
{
    m_contextButton = new QPushButton(this);
    m_contextButton->setObjectName("contextButton");
    m_contextButton->setFocusPolicy(Qt::NoFocus);
    m_contextButton->setCursor(Qt::PointingHandCursor);
    m_contextButton->setFixedSize(26, 20);
    m_contextButton->setIconSize({14, 14});
    m_contextButton->setStyleSheet(
        "QPushButton { background-color: #3f3f46; border: none; border-radius: 4px; padding: 0; min-height: 0; }"
        "QPushButton:hover { background-color: #9147ff; }");
    m_contextButton->hide();
    connect(m_contextButton, &QPushButton::clicked, this, [this]() { emit contextClicked(m_contextButtonId); });
}

void ChatPaintView::setContextRows(const QSet<QString>& contextIds, const QSet<QString>& expandedIds)
{
    m_contextIds = contextIds;
    m_expandedIds = expandedIds;
}

void ChatPaintView::updateContextButton()
{
    if (!m_contextButton) return;
    const auto [index, localY] = m_mousePosition.y() < 0 ? QPair<int, int>{-1, 0} : hitTest(m_mousePosition);
    if (index < 0 || localY >= m_messages[index]->height()) {
        m_contextButton->hide();
        return;
    }
    const QString id = m_messages[index]->messageId();
    const bool isExpanded = m_expandedIds.contains(id);
    m_contextButtonId = id;
    m_contextButton->setIcon(QIcon(isExpanded ? ":/icons/context-collapse.svg" : ":/icons/context-expand.svg"));
    m_contextButton->setToolTip(isExpanded ? "Hide the messages around this one"
        : m_contextIds.contains(id) ? "Show more messages here" : "Show the messages around this one");
    m_contextButton->move(m_scrollBar->x() - m_contextButton->width() - 4, m_mousePosition.y() - localY + 1);
    m_contextButton->show();
}

QString ChatPaintView::userOfElement(const MessageLayout* layout, MessageLayoutElement* element) const
{
    if (auto* mention = dynamic_cast<MentionLayoutElement*>(element)) return mention->username();
    auto* username = dynamic_cast<UsernameLayoutElement*>(element);
    if (!username || layout->message().user().id() == "system") return QString();
    return username->username();
}

void ChatPaintView::onAnimationFrame()
{
    // Periodically refresh animation state (~every 1s = 20 frames at 50ms)
    // This reconnects elements whose QMovie was evicted by ImageCache cleanup
    if (++m_animationFrameCount >= 20) {
        m_animationFrameCount = 0;
        updateAnimations();
    }

    // Only repaint if at least one animation frame actually changed
    bool needsUpdate = false;
    for (const QString& urlKey : m_activeAnimationUrls) {
        // Use local cache to avoid mutex acquisition on every frame tick
        QMovie* movie = m_animationMovieCache.value(urlKey);
        if (!movie) {
            // QPointer auto-nulled (movie evicted) - re-fetch from ImageCache
            movie = ImageCache::instance()->getAnimation(QUrl(urlKey));
            if (movie) {
                m_animationMovieCache[urlKey] = movie;
            }
        }
        if (movie && movie->state() == QMovie::Running) {
            int currentFrame = movie->currentFrameNumber();
            // Check if frame changed since last paint
            if (!m_lastFrameNumbers.contains(urlKey) ||
                m_lastFrameNumbers[urlKey] != currentFrame) {
                m_lastFrameNumbers[urlKey] = currentFrame;
                needsUpdate = true;
            }
        }
    }

    if (needsUpdate) {
        update();
    }
}

void ChatPaintView::onImageLoaded(const QUrl& url, const QPixmap& pixmap)
{
    // An image was loaded - update all messages that use it
    bool needsUpdate = false;
    bool needsRelayout = false;
    int contentWidth = width() - m_scrollBar->width();
    int top = 0;

    for (MessageLayout* layout : m_messages) {
        bool messageNeedsRelayout = false;

        // Check emotes
        for (MessageLayoutElement* element : layout->emoteElements()) {
            auto* emote = dynamic_cast<EmoteLayoutElement*>(element);
            if (emote && emote->url() == url) {
                if (emote->setPixmap(pixmap)) {
                    // Width changed (wide emote), need to relayout this message
                    messageNeedsRelayout = true;
                }
                needsUpdate = true;
            }
        }

        // Check badges
        for (MessageLayoutElement* element : layout->badgeElements()) {
            auto* badge = dynamic_cast<BadgeLayoutElement*>(element);
            if (badge && badge->url() == url) {
                badge->setPixmap(pixmap);
                needsUpdate = true;
            }
        }

        // Relayout message if emote width changed
        if (messageNeedsRelayout) {
            int oldHeight = layout->height();
            layout->layout(contentWidth, m_emoteSize, m_fontSize, m_showTimestamps, m_showBadges);
            int heightDelta = layout->height() - oldHeight;
            m_totalHeight += heightDelta;
            if (top < m_scrollOffset) {
                m_scrollOffset += heightDelta;
            }
            needsRelayout = true;
        }

        top += layout->height();
    }

    if (needsRelayout) {
        updateScrollBar();
    }

    if (needsUpdate) {
        scheduleUpdate();
    }
}

void ChatPaintView::onAnimationLoaded(const QUrl& url, QMovie* movie)
{
    Q_UNUSED(movie);
    // An animation was loaded - update all emotes that use it
    bool needsUpdate = false;

    for (MessageLayout* layout : m_messages) {
        for (MessageLayoutElement* element : layout->emoteElements()) {
            auto* emote = dynamic_cast<EmoteLayoutElement*>(element);
            if (emote && emote->url() == url) {
                // Skip if already has a movie
                if (emote->movie()) {
                    continue;
                }

                emote->setAnimated(true);
                // Get shared movie instance from cache (do NOT delete)
                QMovie* newMovie = ImageCache::instance()->getAnimation(url);
                if (newMovie) {
                    emote->setMovie(newMovie);
                    // Capture static frame as fallback for when movie is evicted
                    QPixmap frame = newMovie->currentPixmap();
                    if (!frame.isNull()) {
                        emote->setPixmap(frame);
                    }
                    trackAnimation(newMovie);
                    needsUpdate = true;
                }
            }
        }
    }

    if (needsUpdate) {
        scheduleUpdate();
    }
}

void ChatPaintView::onBadgesLoaded()
{
    // Badge cache has loaded - update badge URLs for badges that had empty URLs
    BadgeCache* badgeCache = BadgeCache::instance();
    ImageCache* imageCache = ImageCache::instance();

    for (MessageLayout* layout : m_messages) {
        for (MessageLayoutElement* element : layout->badgeElements()) {
            auto* badge = dynamic_cast<BadgeLayoutElement*>(element);
            if (badge && !badge->hasPixmap()) {
                // Try to get URL from cache using the badge ID
                QUrl url = badgeCache->getBadgeUrl(badge->badgeId(), m_channelName);
                if (!url.isEmpty()) {
                    badge->setUrl(url);
                    // Request the image
                    QPixmap pixmap = imageCache->getImage(url);
                    if (!pixmap.isNull()) {
                        badge->setPixmap(pixmap);
                    }
                }
            }
        }
    }

    update();
}

void ChatPaintView::relayoutAllMessages()
{
    // Use lazy layout - invalidate all and use estimated heights
    // Actual layout will happen in paintEvent for visible messages
    const ScrollAnchor anchor = topAnchor();
    m_totalHeight = 0;

    for (MessageLayout* layout : m_messages) {
        layout->invalidateLayout();
        int estimatedHeight = MessageLayout::estimateHeight(layout->message(), m_emoteSize, m_fontSize);
        layout->setEstimatedHeight(estimatedHeight);
        m_totalHeight += estimatedHeight;
    }

    restoreAnchor(anchor);
    updateScrollBar();
    update();
}

void ChatPaintView::updateScrollBar()
{
    const int maxOffset = maxScrollOffset();
    if (maxOffset == 0) {
        m_autoScroll = true;  // Everything fits, nothing to stay paused on
    }
    m_scrollOffset = m_autoScroll ? maxOffset : qBound(0, m_scrollOffset, maxOffset);

    const QSignalBlocker blocker(m_scrollBar);
    m_scrollBar->setVisible(maxOffset > 0);
    m_scrollBar->setRange(0, maxOffset);
    m_scrollBar->setPageStep(height());
    m_scrollBar->setValue(m_scrollOffset);

    updateResumeButton();
    updateContextButton();  // Another row may be below the mouse now
}

void ChatPaintView::updateResumeButton()
{
    if (m_autoScroll || m_staticList) {
        m_newWhilePaused = 0;
        m_resumeButton->hide();
        return;
    }

    const int buttonHeight = 28;
    const int margin = 10;
    const int availableWidth = width() - m_scrollBar->width() - 2 * margin;

    const QString count = QString::number(m_newWhilePaused);
    QString text = "Chat paused";
    if (m_newWhilePaused > 0) {
        text += QString(" – %1 new %2").arg(count, m_newWhilePaused == 1 ? "message" : "messages");
    }
    m_resumeButton->setText(text);
    if (m_resumeButton->sizeHint().width() > availableWidth) {
        // Narrow split pane
        m_resumeButton->setText(m_newWhilePaused > 0 ? count + " new" : "Paused");
    }

    const int buttonWidth = qMin(m_resumeButton->sizeHint().width(), availableWidth);
    m_resumeButton->setGeometry(margin + (availableWidth - buttonWidth) / 2,
                                height() - buttonHeight - margin, buttonWidth, buttonHeight);
    m_resumeButton->show();
}

void ChatPaintView::enforceMessageLimit()
{
    if (m_staticList) return;
    while (m_messages.size() > m_messageLimit) {
        // While paused, keep the messages being read (up to a cap)
        if (!m_autoScroll && m_messages.first()->height() > m_scrollOffset &&
            m_messages.size() <= m_messageLimit + MAX_PAUSED_BACKLOG) {
            break;
        }

        MessageLayout* oldest = m_messages.takeFirst();
        m_totalHeight -= oldest->height();
        m_scrollOffset = qMax(0, m_scrollOffset - oldest->height());
        QString removedId = oldest->messageId();
        m_messageMap.remove(removedId);

        // Clear selection if the removed message was part of it
        if (m_selection.messageStartId == removedId) {
            m_selection.clear();
        }

        // Clear anchor if it was the removed message
        if (m_selectionAnchorMessageId == removedId) {
            m_selectionAnchorMessageId.clear();
        }

        delete oldest;
    }
}

void ChatPaintView::updateSelection(const QPoint& pos)
{
    auto [msgIndex, localY] = hitTest(pos);

    if (msgIndex < 0) {
        // Above all messages
        msgIndex = 0;
        localY = 0;
    } else if (msgIndex >= m_messages.size()) {
        // Below all messages
        msgIndex = m_messages.size() - 1;
        if (msgIndex >= 0) {
            localY = m_messages[msgIndex]->height();
        }
    }

    if (msgIndex >= 0 && msgIndex < m_messages.size()) {
        MessageLayout* layout = m_messages[msgIndex];
        int charIndex = layout->getSelectionIndex(pos.x(), localY);

        int anchorIdx = findMessageIndex(m_selectionAnchorMessageId);
        if (anchorIdx < 0) {
            // Anchor message was removed, reset selection
            m_selection.clear();
            return;
        }

        // Update selection based on anchor and current position
        if (msgIndex < anchorIdx ||
            (msgIndex == anchorIdx && charIndex < m_selectionAnchorChar)) {
            // Selecting backwards
            m_selection.messageStartId = layout->messageId();
            m_selection.charStartIndex = charIndex;
            m_selection.messageEndId = m_selectionAnchorMessageId;
            m_selection.charEndIndex = m_selectionAnchorChar;
        } else {
            // Selecting forwards
            m_selection.messageStartId = m_selectionAnchorMessageId;
            m_selection.charStartIndex = m_selectionAnchorChar;
            m_selection.messageEndId = layout->messageId();
            m_selection.charEndIndex = charIndex;
        }
    }
}

void ChatPaintView::copySelection()
{
    QString text = getSelectedText();
    if (!text.isEmpty()) {
        QApplication::clipboard()->setText(text);
    }
}

QString ChatPaintView::getSelectedText() const
{
    if (!m_selection.isValid()) {
        return QString();
    }

    int startIdx = findMessageIndex(m_selection.messageStartId);
    int endIdx = findMessageIndex(m_selection.messageEndId);

    if (startIdx < 0 || endIdx < 0) {
        return QString();
    }

    QString result;

    for (int i = startIdx; i <= endIdx; i++) {
        if (i < 0 || i >= m_messages.size()) continue;

        MessageLayout* layout = m_messages[i];
        int selStart, selEnd;

        if (i == startIdx && i == endIdx) {
            selStart = qMin(m_selection.charStartIndex, m_selection.charEndIndex);
            selEnd = qMax(m_selection.charStartIndex, m_selection.charEndIndex);
        } else if (i == startIdx) {
            selStart = m_selection.charStartIndex;
            selEnd = layout->totalSelectionCount();
        } else if (i == endIdx) {
            selStart = 0;
            selEnd = m_selection.charEndIndex;
        } else {
            selStart = 0;
            selEnd = layout->totalSelectionCount();
        }

        QString msgText = layout->getSelectedText(selStart, selEnd);
        if (!msgText.isEmpty()) {
            if (!result.isEmpty()) {
                result += "\n";
            }
            result += msgText;
        }
    }

    return result;
}

QPair<int, int> ChatPaintView::hitTest(const QPoint& pos) const
{
    int y = -m_scrollOffset;

    for (int i = 0; i < m_messages.size(); i++) {
        MessageLayout* layout = m_messages[i];
        int msgBottom = y + layout->height();

        if (pos.y() >= y && pos.y() < msgBottom) {
            return {i, pos.y() - y};
        }

        y = msgBottom;
    }

    // If click is below all messages, return last message
    if (pos.y() >= y && !m_messages.isEmpty()) {
        return {m_messages.size() - 1, m_messages.last()->height()};
    }

    // If click is above all messages
    if (pos.y() < -m_scrollOffset) {
        return {0, 0};
    }

    return {-1, 0};
}

int ChatPaintView::findMessageIndex(const QString& messageId) const
{
    if (messageId.isEmpty()) return -1;
    for (int i = 0; i < m_messages.size(); i++) {
        if (m_messages[i]->messageId() == messageId) {
            return i;
        }
    }
    return -1;
}

void ChatPaintView::updateAnimations()
{
    // Find all animated emotes in visible messages (track by URL for safety)
    QSet<QString> newAnimationUrls;
    QHash<QString, QPointer<QMovie>> newMovieCache;

    int y = -m_scrollOffset;
    for (MessageLayout* layout : m_messages) {
        if (y + layout->height() >= 0 && y <= height()) {
            for (MessageLayoutElement* element : layout->emoteElements()) {
                auto* emote = dynamic_cast<EmoteLayoutElement*>(element);
                if (emote && emote->isAnimated()) {
                    QString urlKey = emote->url().toString();
                    newAnimationUrls.insert(urlKey);

                    // Ensure movie is loaded
                    QMovie* movie = emote->movie();
                    if (!movie) {
                        // Try to get shared animation from cache (do NOT delete)
                        movie = ImageCache::instance()->getAnimation(emote->url());
                        if (movie) {
                            emote->setMovie(movie);
                            // Capture static frame as fallback for when movie is evicted
                            QPixmap frame = movie->currentPixmap();
                            if (!frame.isNull()) {
                                emote->setPixmap(frame);
                            }
                        }
                    }

                    if (movie) {
                        newMovieCache[urlKey] = movie;
                    }
                }
            }
        }
        y += layout->height();
    }

    // Stop movies that are no longer visible (use local cache first, avoid mutex)
    for (const QString& urlKey : m_activeAnimationUrls) {
        if (!newAnimationUrls.contains(urlKey)) {
            QMovie* movie = m_animationMovieCache.value(urlKey);
            if (!movie) {
                movie = ImageCache::instance()->getAnimation(QUrl(urlKey));
            }
            if (movie && movie->state() == QMovie::Running) {
                movie->stop();
            }
        }
    }

    // Start movies that are now visible
    for (const QString& urlKey : newAnimationUrls) {
        QMovie* movie = newMovieCache.value(urlKey);
        if (!movie) {
            movie = ImageCache::instance()->getAnimation(QUrl(urlKey));
            if (movie) {
                newMovieCache[urlKey] = movie;
            }
        }
        if (movie && movie->state() != QMovie::Running) {
            movie->start();
        }
    }

    m_activeAnimationUrls = newAnimationUrls;
    m_animationMovieCache = newMovieCache;

    // Start/stop animation timer based on whether we have animations
    if (!m_activeAnimationUrls.isEmpty() && !m_animationTimer->isActive()) {
        m_animationTimer->start();
    } else if (m_activeAnimationUrls.isEmpty() && m_animationTimer->isActive()) {
        m_animationTimer->stop();
    }
}

void ChatPaintView::trackAnimation(QMovie* movie)
{
    // This function is kept for compatibility but does nothing useful now
    // since we track by URL. The movie will be started via updateAnimations()
    if (movie && movie->state() != QMovie::Running) {
        movie->start();
    }
    if (!m_animationTimer->isActive()) {
        m_animationTimer->start();
    }
}

DropZone ChatPaintView::detectDropZone(const QPoint& pos) const
{
    int w = width();
    int h = height();
    int edgeSize = qMin(w, h) / 4;

    if (pos.x() < edgeSize) return DropZone::Left;
    if (pos.x() > w - edgeSize) return DropZone::Right;
    if (pos.y() < edgeSize) return DropZone::Top;
    if (pos.y() > h - edgeSize) return DropZone::Bottom;

    return DropZone::Center;
}

void ChatPaintView::dragEnterEvent(QDragEnterEvent* event)
{
    qDebug() << "[ChatPaintView] dragEnterEvent, acceptDrops=" << acceptDrops();
    // Accept channel drops for split view (including pane and video drags)
    if (ViewDrag::accepts(event->mimeData())) {
        qDebug() << "[ChatPaintView] Accepting drag";
        event->acceptProposedAction();
        m_currentDropZone = detectDropZone(event->position().toPoint());
        update();
    } else {
        qDebug() << "[ChatPaintView] Rejecting drag - unknown format";
    }
}

void ChatPaintView::dragMoveEvent(QDragMoveEvent* event)
{
    if (ViewDrag::accepts(event->mimeData())) {
        DropZone newZone = detectDropZone(event->position().toPoint());
        if (newZone != m_currentDropZone) {
            m_currentDropZone = newZone;
            update();
        }
        event->acceptProposedAction();
    }
}

void ChatPaintView::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_currentDropZone = DropZone::None;
    update();
}

void ChatPaintView::dropEvent(QDropEvent* event)
{
    qDebug() << "[ChatPaintView] dropEvent received, acceptDrops=" << acceptDrops();
    DropZone zone = detectDropZone(event->position().toPoint());
    m_currentDropZone = DropZone::None;
    update();
    qDebug() << "[ChatPaintView] emitting dropReceived, zone=" << static_cast<int>(zone);
    emit dropReceived(event, zone);
}
