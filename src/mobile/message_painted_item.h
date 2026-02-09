#ifndef MESSAGE_PAINTED_ITEM_H
#define MESSAGE_PAINTED_ITEM_H

#include <QQuickPaintedItem>
#include <QQmlEngine>
#include <QTimer>
#include <QSet>
#include "ui/chat/message_layout.h"
#include "services/chat_connection_manager.h"

/**
 * QQuickPaintedItem that renders a chat message using MessageLayout (QPainter).
 * This reuses the desktop rendering code for mobile.
 */
class MessagePaintedItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString connectionKey READ connectionKey WRITE setConnectionKey NOTIFY connectionKeyChanged)
    Q_PROPERTY(int messageIndex READ messageIndex WRITE setMessageIndex NOTIFY messageIndexChanged)
    Q_PROPERTY(int emoteSize READ emoteSize WRITE setEmoteSize NOTIFY emoteSizeChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(bool showBadges READ showBadges WRITE setShowBadges NOTIFY showBadgesChanged)
    Q_PROPERTY(int calculatedHeight READ calculatedHeight NOTIFY calculatedHeightChanged)

public:
    explicit MessagePaintedItem(QQuickItem* parent = nullptr);
    ~MessagePaintedItem() override;

    void paint(QPainter* painter) override;

    QString connectionKey() const { return m_connectionKey.toString(); }
    void setConnectionKey(const QString& key);

    int messageIndex() const { return m_messageIndex; }
    void setMessageIndex(int index);

    int emoteSize() const { return m_emoteSize; }
    void setEmoteSize(int size);

    int fontSize() const { return m_fontSize; }
    void setFontSize(int size);

    bool showBadges() const { return m_showBadges; }
    void setShowBadges(bool show);

    int calculatedHeight() const { return m_layout ? m_layout->height() : 0; }

signals:
    void connectionKeyChanged();
    void messageIndexChanged();
    void emoteSizeChanged();
    void fontSizeChanged();
    void showBadgesChanged();
    void calculatedHeightChanged();

private slots:
    void onAnimationTick();

private:
    void invalidateLayout();
    void doLayout();
    void setupAnimations();

    ConnectionKey m_connectionKey;
    int m_messageIndex = -1;
    int m_emoteSize = 28;
    int m_fontSize = 14;
    bool m_showBadges = true;
    bool m_hasAnimatedEmotes = false;

    std::unique_ptr<MessageLayout> m_layout;

    // Shared animation timer for all instances
    static QTimer* s_animationTimer;
    static QSet<MessagePaintedItem*> s_animatedItems;
    static void ensureAnimationTimer();
};

#endif // MESSAGE_PAINTED_ITEM_H
