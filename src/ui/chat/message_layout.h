#ifndef MESSAGE_LAYOUT_H
#define MESSAGE_LAYOUT_H

#include <QList>
#include <QString>
#include <QFont>
#include <QPainter>
#include "core/models/chat_message.h"

class MessageLayoutElement;
class ImageCache;

// Layout for a single chat message
// Contains pre-calculated positions for all elements
class MessageLayout {
public:
    explicit MessageLayout(const ChatMessage& message);
    ~MessageLayout();

    // Disallow copy (owns elements)
    MessageLayout(const MessageLayout&) = delete;
    MessageLayout& operator=(const MessageLayout&) = delete;

    // Calculate layout for given width
    void layout(int width, int emoteSize, int fontSize, bool showTimestamp, bool showBadges);

    // Re-layout if width changed
    void relayoutIfNeeded(int width);

    // Paint the message at given Y offset
    void paint(QPainter& painter, int y, int selectionStart, int selectionEnd);

    // Get total height
    int height() const { return m_height; }

    // Check if layout has been calculated
    bool needsLayout() const { return m_needsLayout; }

    // Set estimated height for deferred layout
    void setEstimatedHeight(int height) { m_height = height; }

    // Invalidate layout (mark as needing recalculation)
    void invalidateLayout() { m_needsLayout = true; }

    // Calculate estimated height based on message content (static helper)
    static int estimateHeight(const ChatMessage& message, int emoteSize, int fontSize);

    // Time of day in the user's format, with the date in front if wanted
    static QString timeLabel(const QDateTime& time, bool withDate);

    // Get layout width (for detecting resize)
    int layoutWidth() const { return m_layoutWidth; }

    // Get message ID
    QString messageId() const { return m_message.id(); }

    // Get the underlying message
    const ChatMessage& message() const { return m_message; }

    // Selection support
    int totalSelectionCount() const { return m_totalSelectionCount; }
    QString getSelectedText(int startIndex, int endIndex) const;

    // Whether the name or the text contains this, in any case
    bool contains(const QString& text) const;
    // Where it is, relative to the message. Needs the layout.
    QList<QRect> findText(const QString& text) const;

    // Hit testing
    MessageLayoutElement* elementAt(int x, int y) const;
    int getSelectionIndex(int x, int y) const;

    // Get all emote elements (for animation tracking)
    QList<MessageLayoutElement*> emoteElements() const;

    // Get all badge elements (for image loading)
    QList<MessageLayoutElement*> badgeElements() const;

    // Get all elements
    const QList<MessageLayoutElement*>& elements() const { return m_elements; }

    // Check if message should have highlight background
    bool isHighlighted() const;
    bool isSubscription() const;
    bool isRaid() const;

    // Mark as deleted
    void setDeleted(bool deleted);
    bool isDeleted() const { return m_isDeleted; }

    // Shown below the message. Needs a new layout afterwards
    void setTranslation(const QString& translation) { m_message.setTranslation(translation); }

private:
    void clearElements();
    void addTimestamp();
    void addBadges();
    void addUsername();
    void addSpeechIcon();  // Instead of a name
    void addMessageContent();
    void addText(const QString& text, const QColor& color, const QFont& font);
    void addTranslation();
    int dividerHeight() const;  // 0 unless this is the last restored message
    void paintDivider(QPainter& painter, int y) const;

    // Helper to add element and advance position
    void addElement(MessageLayoutElement* element);

    // Start a new line
    void newLine();

    // Finalize current line (set line heights for vertical centering)
    void finalizeLine();

    // Get appropriate font
    QFont getFont(bool bold = false) const;

    ChatMessage m_message;
    QList<MessageLayoutElement*> m_elements;

    int m_layoutWidth = 0;
    int m_height = 0;
    int m_emoteSize = 28;
    int m_fontSize = 10;
    bool m_showTimestamp = true;
    bool m_showBadges = true;
    bool m_isDeleted = false;
    bool m_needsLayout = true;  // True until layout() is called

    // Layout state during calculation
    int m_currentX = 0;
    int m_currentY = 0;
    int m_lineHeight = 0;
    int m_selectionIndex = 0;
    int m_totalSelectionCount = 0;
    int m_lineStartIndex = 0;  // Index of first element on current line

    // Margins
    static constexpr int MARGIN_LEFT = 8;
    static constexpr int MARGIN_RIGHT = 8;
    static constexpr int MARGIN_TOP = 2;
    static constexpr int MARGIN_BOTTOM = 2;
    static constexpr int ELEMENT_SPACING = 0;  // Text already has spaces built in
    static constexpr int LINE_SPACING = 2;
    static constexpr int DIVIDER_MARGIN = 6;
    static constexpr int SPEECH_ICON_SIZE = 14;
    static constexpr qreal RESTORED_OPACITY = 0.75;
};

#endif // MESSAGE_LAYOUT_H
