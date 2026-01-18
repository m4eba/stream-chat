#ifndef MESSAGE_LAYOUT_ELEMENT_H
#define MESSAGE_LAYOUT_ELEMENT_H

#include <QRect>
#include <QString>
#include <QColor>
#include <QUrl>
#include <QPainter>
#include <QPixmap>
#include <QPointer>

class QMovie;

// Base class for all layout elements in a message
class MessageLayoutElement {
public:
    virtual ~MessageLayoutElement() = default;

    // Position and size within the message
    QRect rect() const { return m_rect; }
    void setRect(const QRect& rect) { m_rect = rect; }
    void setPos(int x, int y) { m_rect.moveTo(x, y); }

    // Selection support
    int selectionStart() const { return m_selectionStart; }
    void setSelectionStart(int start) { m_selectionStart = start; }
    int selectionCount() const { return m_selectionCount; }

    // Rendering
    virtual void paint(QPainter& painter, int offsetY, int selStart, int selEnd) = 0;

    // Get the text to copy when this element is selected
    virtual QString getCopyText() const = 0;

    // Get character index at x position (for selection)
    virtual int getMouseIndex(int x) const = 0;

    // Get x position for character index (for cursor positioning)
    virtual int getXFromIndex(int index) const = 0;

    // Whether this element is selectable
    virtual bool isSelectable() const { return true; }

    // Link handling
    virtual bool hasLink() const { return false; }
    virtual QString getLink() const { return QString(); }

    // Tooltip
    virtual QString getTooltip() const { return QString(); }

    // Line height for vertical centering
    void setLineHeight(int height) { m_lineHeight = height; }
    int lineHeight() const { return m_lineHeight; }

protected:
    QRect m_rect;
    int m_selectionStart = 0;
    int m_selectionCount = 0;
    int m_lineHeight = 0;  // Height of the line this element is on
};

// Text element - a run of text with consistent styling
class TextLayoutElement : public MessageLayoutElement {
public:
    TextLayoutElement(const QString& text, const QColor& color, const QFont& font,
                      bool strikethrough = false);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return m_text; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;

    int calculateWidth(const QFontMetrics& fm) const;

private:
    QString m_text;
    QColor m_color;
    QFont m_font;
    bool m_strikethrough;
};

// Emote element - static or animated emote
class EmoteLayoutElement : public MessageLayoutElement {
public:
    EmoteLayoutElement(const QString& code, const QUrl& url, int size, bool animated);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return m_code; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;
    QString getTooltip() const override { return m_code; }

    bool isAnimated() const { return m_animated; }
    void setAnimated(bool animated) { m_animated = animated; }
    QUrl url() const { return m_url; }

    // Returns true if the width changed (needs relayout)
    bool setPixmap(const QPixmap& pixmap);
    void setMovie(QMovie* movie) { m_movie = movie; }
    QMovie* movie() const { return m_movie; }

private:
    QString m_code;
    QUrl m_url;
    int m_size;
    bool m_animated;
    QPixmap m_pixmap;
    QPointer<QMovie> m_movie;  // Weak ref - auto-nulls when movie deleted
    mutable int m_lastFrameNumber = -1;  // For animation frame caching
    mutable QPixmap m_scaledFrame;       // Cached scaled animation frame
};

// Badge element - user badge (not selectable)
class BadgeLayoutElement : public MessageLayoutElement {
public:
    BadgeLayoutElement(const QString& badgeId, const QString& name, const QUrl& url, int size);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return QString(); }
    int getMouseIndex(int x) const override { return m_selectionStart; }
    int getXFromIndex(int index) const override { return m_rect.x(); }
    bool isSelectable() const override { return false; }
    QString getTooltip() const override { return m_name; }

    QString badgeId() const { return m_badgeId; }
    QUrl url() const { return m_url; }
    void setUrl(const QUrl& url) { m_url = url; }
    void setPixmap(const QPixmap& pixmap);
    bool hasPixmap() const { return !m_pixmap.isNull(); }

private:
    QString m_badgeId;  // Full badge ID (e.g., "subscriber/12")
    QString m_name;
    QUrl m_url;
    int m_size;
    QPixmap m_pixmap;
};

// Username element - clickable username
class UsernameLayoutElement : public MessageLayoutElement {
public:
    UsernameLayoutElement(const QString& username, const QString& displayName,
                          const QColor& color, const QFont& font, bool withColon = true);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return m_displayText; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;

    QString username() const { return m_username; }
    int calculateWidth(const QFontMetrics& fm) const;

private:
    QString m_username;
    QString m_displayText;
    QColor m_color;
    QFont m_font;
};

// Mention element - @username with background
class MentionLayoutElement : public MessageLayoutElement {
public:
    MentionLayoutElement(const QString& username, const QFont& font);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return "@" + m_username; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;

    QString username() const { return m_username; }
    int calculateWidth(const QFontMetrics& fm) const;

private:
    QString m_username;
    QFont m_font;
};

// Link element - clickable URL
class LinkLayoutElement : public MessageLayoutElement {
public:
    LinkLayoutElement(const QString& url, const QFont& font);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return m_url; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;

    bool hasLink() const override { return true; }
    QString getLink() const override { return m_url; }
    int calculateWidth(const QFontMetrics& fm) const;

private:
    QString m_url;
    QFont m_font;
};

// Timestamp element - message timestamp
class TimestampLayoutElement : public MessageLayoutElement {
public:
    TimestampLayoutElement(const QString& text, const QFont& font);

    void paint(QPainter& painter, int offsetY, int selStart, int selEnd) override;
    QString getCopyText() const override { return m_text + " "; }
    int getMouseIndex(int x) const override;
    int getXFromIndex(int index) const override;

    int calculateWidth(const QFontMetrics& fm) const;

private:
    QString m_text;
    QFont m_font;
};

#endif // MESSAGE_LAYOUT_ELEMENT_H
