#include "message_painted_item.h"
#include "ui/chat/message_layout_element.h"
#include "services/image_cache.h"
#include "core/logging.h"
#include <QPainter>
#include <QMovie>

// Static member initialization
QTimer* MessagePaintedItem::s_animationTimer = nullptr;
QSet<MessagePaintedItem*> MessagePaintedItem::s_animatedItems;

void MessagePaintedItem::ensureAnimationTimer()
{
    if (!s_animationTimer) {
        s_animationTimer = new QTimer();
        s_animationTimer->setInterval(33);  // ~30 FPS
        s_animationTimer->start();
    }
}

MessagePaintedItem::MessagePaintedItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    ensureAnimationTimer();
    connect(s_animationTimer, &QTimer::timeout, this, &MessagePaintedItem::onAnimationTick);

    // Re-layout when width changes
    connect(this, &QQuickItem::widthChanged, this, [this]() {
        if (width() > 0 && m_messageIndex >= 0) {
            invalidateLayout();
        }
    });
}

MessagePaintedItem::~MessagePaintedItem()
{
    s_animatedItems.remove(this);
}

void MessagePaintedItem::setConnectionKey(const QString& key)
{
    ConnectionKey newKey = ConnectionKey::fromString(key);
    if (newKey == m_connectionKey) return;

    m_connectionKey = newKey;
    invalidateLayout();
    emit connectionKeyChanged();
}

void MessagePaintedItem::setMessageIndex(int index)
{
    if (index == m_messageIndex) return;

    m_messageIndex = index;
    invalidateLayout();
    emit messageIndexChanged();
}

void MessagePaintedItem::setEmoteSize(int size)
{
    if (size == m_emoteSize) return;

    m_emoteSize = size;
    invalidateLayout();
    emit emoteSizeChanged();
}

void MessagePaintedItem::setFontSize(int size)
{
    if (size == m_fontSize) return;

    m_fontSize = size;
    invalidateLayout();
    emit fontSizeChanged();
}

void MessagePaintedItem::setShowBadges(bool show)
{
    if (show == m_showBadges) return;

    m_showBadges = show;
    invalidateLayout();
    emit showBadgesChanged();
}

void MessagePaintedItem::invalidateLayout()
{
    m_hasAnimatedEmotes = false;
    s_animatedItems.remove(this);

    // Schedule layout update on main thread (we might be called from render thread)
    QMetaObject::invokeMethod(this, &MessagePaintedItem::doLayout, Qt::QueuedConnection);
}

void MessagePaintedItem::doLayout()
{
    // Skip if width not set yet - will be called again when width changes
    if (width() <= 0) {
        return;
    }

    // Get the message from ChatConnectionManager
    auto* conn = ChatConnectionManager::instance()->getConnection(m_connectionKey);
    if (!conn || m_messageIndex < 0 || m_messageIndex >= conn->messages.size()) {
        m_layout.reset();
        m_hasAnimatedEmotes = false;
        s_animatedItems.remove(this);
        emit calculatedHeightChanged();
        update();
        return;
    }

    const ChatMessage& msg = conn->messages.at(m_messageIndex);

    // Create or update layout
    m_layout = std::make_unique<MessageLayout>(msg);
    m_layout->layout(static_cast<int>(width()), m_emoteSize, m_fontSize, false, m_showBadges);

    // Update item height to match layout
    int newHeight = m_layout->height();
    if (static_cast<int>(height()) != newHeight) {
        setImplicitHeight(newHeight);
        emit calculatedHeightChanged();
    }

    // Setup animations (already on main thread)
    setupAnimations();

    // Request repaint
    update();
}


void MessagePaintedItem::setupAnimations()
{
    if (!m_layout) return;

    m_hasAnimatedEmotes = false;

    // Find all emote elements and set up their QMovie if animated
    for (MessageLayoutElement* element : m_layout->emoteElements()) {
        EmoteLayoutElement* emote = dynamic_cast<EmoteLayoutElement*>(element);
        if (emote && emote->isAnimated()) {
            QMovie* movie = ImageCache::instance()->getAnimation(emote->url());
            if (movie) {
                emote->setMovie(movie);
                if (movie->state() != QMovie::Running) {
                    movie->start();
                }
                m_hasAnimatedEmotes = true;
            }
        }
    }

    // Track this item for animation updates
    if (m_hasAnimatedEmotes) {
        s_animatedItems.insert(this);
    } else {
        s_animatedItems.remove(this);
    }
}

void MessagePaintedItem::onAnimationTick()
{
    // Only repaint if this item has animated emotes and is visible
    if (m_hasAnimatedEmotes && isVisible()) {
        update();
    }
}

void MessagePaintedItem::paint(QPainter* painter)
{
    // Fill background first
    painter->fillRect(0, 0, width(), height(), QColor("#0e0e10"));

    // Paint the message if we have a layout (layout happens on main thread)
    if (m_layout) {
        m_layout->paint(*painter, 0, -1, -1);
    }
}
