#ifndef MESSAGE_PAINTED_ITEM_H
#define MESSAGE_PAINTED_ITEM_H

#include <QQuickPaintedItem>
#include <QQmlEngine>
#include <QTimer>
#include <QSet>
#include "ui/chat/message_layout.h"
#include "core/models/chat_message.h"
#include <QVariant>
#include <memory>
#include <optional>

class EmoteLayoutElement;

/**
 * QQuickPaintedItem that renders a chat message using MessageLayout (QPainter).
 * This reuses the desktop rendering code for mobile.
 */
class MessagePaintedItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariant message READ message WRITE setMessage NOTIFY messageChanged)
    Q_PROPERTY(int emoteSize READ emoteSize WRITE setEmoteSize NOTIFY emoteSizeChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(bool showBadges READ showBadges WRITE setShowBadges NOTIFY showBadgesChanged)
    Q_PROPERTY(bool showDeleted READ showDeleted WRITE setShowDeleted NOTIFY showDeletedChanged)
    Q_PROPERTY(int calculatedHeight READ calculatedHeight NOTIFY calculatedHeightChanged)

public:
    explicit MessagePaintedItem(QQuickItem* parent = nullptr);
    ~MessagePaintedItem() override;

    void paint(QPainter* painter) override;

    QVariant message() const { return m_message ? QVariant::fromValue(*m_message) : QVariant(); }
    void setMessage(const QVariant& message);

    int emoteSize() const { return m_emoteSize; }
    void setEmoteSize(int size);

    int fontSize() const { return m_fontSize; }
    void setFontSize(int size);

    bool showBadges() const { return m_showBadges; }
    void setShowBadges(bool show);

    // Whether the text of deleted messages stays readable
    bool showDeleted() const { return m_showDeleted; }
    void setShowDeleted(bool show);

    int calculatedHeight() const { return m_layout ? m_layout->height() : 0; }

signals:
    void messageChanged();
    void emoteSizeChanged();
    void fontSizeChanged();
    void showBadgesChanged();
    void showDeletedChanged();
    void calculatedHeightChanged();

protected:
    void componentComplete() override;

private slots:
    void onAnimationTick();

private:
    void onImageLoaded(const QUrl& url);
    void onAnimationLoaded(const QUrl& url);
    void invalidateLayout();
    void doLayout();
    void setupAnimations();
    QList<EmoteLayoutElement*> emotes() const;

    std::optional<ChatMessage> m_message;
    int m_emoteSize = 28;
    int m_fontSize = 14;
    bool m_showBadges = true;
    bool m_showDeleted = true;
    bool m_hasAnimatedEmotes = false;

    std::unique_ptr<MessageLayout> m_layout;

    // Shared animation timer for all instances
    static QTimer* s_animationTimer;
    static QSet<MessagePaintedItem*> s_animatedItems;
    static void ensureAnimationTimer();
};

#endif // MESSAGE_PAINTED_ITEM_H
