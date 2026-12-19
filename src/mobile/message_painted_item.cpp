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

    connect(ImageCache::instance(), &ImageCache::imageLoaded, this, &MessagePaintedItem::onImageLoaded);
    connect(ImageCache::instance(), &ImageCache::animationLoaded, this, &MessagePaintedItem::onAnimationLoaded);

    // Re-layout when width changes
    connect(this, &QQuickItem::widthChanged, this, [this]() {
        if (width() > 0 && m_message) {
            invalidateLayout();
        }
    });
}

MessagePaintedItem::~MessagePaintedItem()
{
    s_animatedItems.remove(this);
}

void MessagePaintedItem::setMessage(const QVariant& message)
{
    if (message.canConvert<ChatMessage>()) {
        m_message = message.value<ChatMessage>();
    } else {
        m_message.reset();
    }
    invalidateLayout();
    emit messageChanged();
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

void MessagePaintedItem::setShowDeleted(bool show)
{
    if (show == m_showDeleted) return;

    m_showDeleted = show;
    if (m_message && m_message->isDeleted()) invalidateLayout();
    emit showDeletedChanged();
}

void MessagePaintedItem::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    // Have the real height before the ListView positions this item, so it doesn't shift later
    doLayout();
}

void MessagePaintedItem::invalidateLayout()
{
    if (!isComponentComplete()) return;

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

    if (!m_message) {
        m_layout.reset();
        m_hasAnimatedEmotes = false;
        s_animatedItems.remove(this);
        emit calculatedHeightChanged();
        update();
        return;
    }

    // Create or update layout
    ChatMessage shown = *m_message;
    if (shown.isDeleted() && !m_showDeleted) {
        shown.setMessageType(MessageType::Chat);
        shown.setFragments({MessageFragment::createText("<message deleted>")});
        shown.setDeleted(false);
    }
    m_layout = std::make_unique<MessageLayout>(shown);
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

QList<EmoteLayoutElement*> MessagePaintedItem::emotes() const
{
    QList<EmoteLayoutElement*> result;
    if (!m_layout) return result;
    for (MessageLayoutElement* element : m_layout->emoteElements()) {
        if (auto* emote = dynamic_cast<EmoteLayoutElement*>(element)) result.append(emote);
    }
    return result;
}

void MessagePaintedItem::onImageLoaded(const QUrl& url)
{
    if (!m_layout) return;
    bool used = false;
    for (const auto* emote : emotes()) used |= emote->url() == url;
    for (const auto* element : m_layout->badgeElements()) {
        const auto* badge = dynamic_cast<const BadgeLayoutElement*>(element);
        used |= badge && badge->url() == url;
    }
    if (used) invalidateLayout();  // The image may be wider than the space kept for it
}

void MessagePaintedItem::onAnimationLoaded(const QUrl& url)
{
    for (const auto* emote : emotes()) {
        if (emote->url() == url && !emote->movie()) {
            invalidateLayout();
            return;
        }
    }
}

void MessagePaintedItem::setupAnimations()
{
    if (!m_layout) return;

    m_hasAnimatedEmotes = false;

    for (EmoteLayoutElement* emote : emotes()) {
        // Providers don't always tell which emotes are animated, the image data does
        if (!emote->isAnimated() && !ImageCache::instance()->hasAnimation(emote->url())) continue;
        emote->setAnimated(true);
        if (QMovie* movie = ImageCache::instance()->getAnimation(emote->url())) {
            emote->setMovie(movie);
            m_hasAnimatedEmotes = true;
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
        // The cache deletes animations nobody asked for in a while
        for (EmoteLayoutElement* emote : emotes()) {
            if (emote->isAnimated()) emote->setMovie(ImageCache::instance()->getAnimation(emote->url()));
        }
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
