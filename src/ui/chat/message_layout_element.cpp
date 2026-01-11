#include "message_layout_element.h"
#include <QFontMetrics>
#include <QMovie>

// Selection highlight color
static const QColor SELECTION_COLOR(0, 120, 215, 100);

// ============================================================================
// TextLayoutElement
// ============================================================================

TextLayoutElement::TextLayoutElement(const QString& text, const QColor& color,
                                     const QFont& font, bool strikethrough)
    : m_text(text)
    , m_color(color)
    , m_font(font)
    , m_strikethrough(strikethrough)
{
    m_selectionCount = text.length();
}

void TextLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    painter.setFont(m_font);
    QFontMetrics fm(m_font);

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;
    int baseline = y + fm.ascent();

    // Calculate selection within this element
    int localSelStart = qMax(0, selStart - m_selectionStart);
    int localSelEnd = qMin(m_selectionCount, selEnd - m_selectionStart);

    if (localSelStart < localSelEnd && localSelEnd > 0) {
        // Draw selection highlight
        int selX1 = m_rect.x() + fm.horizontalAdvance(m_text.left(localSelStart));
        int selX2 = m_rect.x() + fm.horizontalAdvance(m_text.left(localSelEnd));
        painter.fillRect(selX1, y, selX2 - selX1, m_rect.height(), SELECTION_COLOR);
    }

    // Draw text
    painter.setPen(m_color);
    painter.drawText(m_rect.x(), baseline, m_text);

    // Draw strikethrough if needed
    if (m_strikethrough) {
        int strikeY = y + fm.height() / 2;
        painter.drawLine(m_rect.x(), strikeY, m_rect.right(), strikeY);
    }
}

int TextLayoutElement::getMouseIndex(int x) const
{
    QFontMetrics fm(m_font);
    int relX = x - m_rect.x();

    if (relX <= 0) return m_selectionStart;
    if (relX >= m_rect.width()) return m_selectionStart + m_selectionCount;

    // Find character at position
    for (int i = 0; i <= m_text.length(); i++) {
        int charX = fm.horizontalAdvance(m_text.left(i));
        if (charX >= relX) {
            // Check if closer to previous or current character
            if (i > 0) {
                int prevX = fm.horizontalAdvance(m_text.left(i - 1));
                if (relX - prevX < charX - relX) {
                    return m_selectionStart + i - 1;
                }
            }
            return m_selectionStart + i;
        }
    }
    return m_selectionStart + m_selectionCount;
}

int TextLayoutElement::getXFromIndex(int index) const
{
    int localIndex = index - m_selectionStart;
    localIndex = qBound(0, localIndex, m_text.length());
    QFontMetrics fm(m_font);
    return m_rect.x() + fm.horizontalAdvance(m_text.left(localIndex));
}

int TextLayoutElement::calculateWidth(const QFontMetrics& fm) const
{
    return fm.horizontalAdvance(m_text);
}

// ============================================================================
// EmoteLayoutElement
// ============================================================================

EmoteLayoutElement::EmoteLayoutElement(const QString& code, const QUrl& url,
                                       int size, bool animated)
    : m_code(code)
    , m_url(url)
    , m_size(size)
    , m_animated(animated)
{
    m_selectionCount = 1;  // Emote counts as 1 character for selection
    m_rect.setSize(QSize(size, size));  // Default square, will be adjusted when image loads
}

void EmoteLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;

    // Check if selected
    bool selected = (m_selectionStart >= selStart && m_selectionStart < selEnd);
    if (selected) {
        painter.fillRect(m_rect.x(), y, m_rect.width(), m_rect.height(), SELECTION_COLOR);
    }

    QPixmap pixmap;
    if (m_animated && m_movie) {
        pixmap = m_movie->currentPixmap();
        if (m_url.toString().contains("kick.com")) {
            static int kickDrawCount = 0;
            if (kickDrawCount < 10) {
                qDebug() << "[Kick] Animated emote:" << m_code
                         << "movie state:" << m_movie->state()
                         << "frameCount:" << m_movie->frameCount()
                         << "currentPixmap valid:" << !pixmap.isNull()
                         << "size:" << pixmap.size();
                kickDrawCount++;
            }
        }
    } else {
        pixmap = m_pixmap;
        if (m_url.toString().contains("kick.com") && m_animated) {
            static int kickNoMovieCount = 0;
            if (kickNoMovieCount < 5) {
                qDebug() << "[Kick] Animated but no movie:" << m_code << "m_movie:" << (m_movie != nullptr);
                kickNoMovieCount++;
            }
        }
    }

    if (!pixmap.isNull()) {
        if (m_url.toString().contains("7tv")) {
            static int drawCount = 0;
            if (drawCount < 5) {
                qDebug() << "[7TV:21] Drawing emote:" << m_code << "size:" << pixmap.size();
                drawCount++;
            }
        }
        // Scale to fit height while preserving aspect ratio
        QPixmap scaled = pixmap.scaledToHeight(m_size, Qt::SmoothTransformation);
        int drawX = m_rect.x() + (m_rect.width() - scaled.width()) / 2;
        int drawY = y + (m_rect.height() - scaled.height()) / 2;
        painter.drawPixmap(drawX, drawY, scaled);
    } else {
        if (m_url.toString().contains("7tv")) {
            static int noPixmapCount = 0;
            if (noPixmapCount < 5) {
                qDebug() << "[7TV:21] NO PIXMAP for emote:" << m_code << "url:" << m_url.toString().left(50);
                noPixmapCount++;
            }
        }
    }
}

int EmoteLayoutElement::getMouseIndex(int x) const
{
    // Emote is atomic - clicking anywhere returns its index
    if (x < m_rect.center().x()) {
        return m_selectionStart;
    }
    return m_selectionStart + 1;
}

int EmoteLayoutElement::getXFromIndex(int index) const
{
    if (index <= m_selectionStart) {
        return m_rect.x();
    }
    return m_rect.right();
}

bool EmoteLayoutElement::setPixmap(const QPixmap& pixmap)
{
    m_pixmap = pixmap;
    if (!pixmap.isNull()) {
        // Update width based on aspect ratio
        int newWidth = (pixmap.width() * m_size) / pixmap.height();
        if (newWidth != m_rect.width()) {
            m_rect.setWidth(newWidth);
            return true;  // Width changed, needs relayout
        }
    }
    return false;
}

// ============================================================================
// BadgeLayoutElement
// ============================================================================

BadgeLayoutElement::BadgeLayoutElement(const QString& badgeId, const QString& name, const QUrl& url, int size)
    : m_badgeId(badgeId)
    , m_name(name)
    , m_url(url)
    , m_size(size)
{
    m_selectionCount = 0;  // Badges are not selectable
    m_rect.setSize(QSize(size, size));
}

void BadgeLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    Q_UNUSED(selStart)
    Q_UNUSED(selEnd)

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;

    if (!m_pixmap.isNull()) {
        QPixmap scaled = m_pixmap.scaled(m_size, m_size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        painter.drawPixmap(m_rect.x(), y, scaled);
    }
}

void BadgeLayoutElement::setPixmap(const QPixmap& pixmap)
{
    m_pixmap = pixmap;
}

// ============================================================================
// UsernameLayoutElement
// ============================================================================

UsernameLayoutElement::UsernameLayoutElement(const QString& username,
                                             const QString& displayName,
                                             const QColor& color,
                                             const QFont& font,
                                             bool withColon)
    : m_username(username)
    , m_color(color)
    , m_font(font)
{
    m_displayText = displayName.isEmpty() ? username : displayName;
    if (withColon) {
        m_displayText += ": ";  // Include trailing space
    }
    m_selectionCount = m_displayText.length();
}

void UsernameLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    painter.setFont(m_font);
    QFontMetrics fm(m_font);

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;
    int baseline = y + fm.ascent();

    // Calculate selection within this element
    int localSelStart = qMax(0, selStart - m_selectionStart);
    int localSelEnd = qMin(m_selectionCount, selEnd - m_selectionStart);

    if (localSelStart < localSelEnd && localSelEnd > 0) {
        int selX1 = m_rect.x() + fm.horizontalAdvance(m_displayText.left(localSelStart));
        int selX2 = m_rect.x() + fm.horizontalAdvance(m_displayText.left(localSelEnd));
        painter.fillRect(selX1, y, selX2 - selX1, m_rect.height(), SELECTION_COLOR);
    }

    painter.setPen(m_color);
    painter.drawText(m_rect.x(), baseline, m_displayText);
}

int UsernameLayoutElement::getMouseIndex(int x) const
{
    QFontMetrics fm(m_font);
    int relX = x - m_rect.x();

    if (relX <= 0) return m_selectionStart;
    if (relX >= m_rect.width()) return m_selectionStart + m_selectionCount;

    for (int i = 0; i <= m_displayText.length(); i++) {
        int charX = fm.horizontalAdvance(m_displayText.left(i));
        if (charX >= relX) {
            if (i > 0) {
                int prevX = fm.horizontalAdvance(m_displayText.left(i - 1));
                if (relX - prevX < charX - relX) {
                    return m_selectionStart + i - 1;
                }
            }
            return m_selectionStart + i;
        }
    }
    return m_selectionStart + m_selectionCount;
}

int UsernameLayoutElement::getXFromIndex(int index) const
{
    int localIndex = index - m_selectionStart;
    localIndex = qBound(0, localIndex, m_displayText.length());
    QFontMetrics fm(m_font);
    return m_rect.x() + fm.horizontalAdvance(m_displayText.left(localIndex));
}

int UsernameLayoutElement::calculateWidth(const QFontMetrics& fm) const
{
    return fm.horizontalAdvance(m_displayText);
}

// ============================================================================
// MentionLayoutElement
// ============================================================================

MentionLayoutElement::MentionLayoutElement(const QString& username, const QFont& font)
    : m_username(username)
    , m_font(font)
{
    m_selectionCount = username.length() + 1;  // +1 for @
}

void MentionLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    painter.setFont(m_font);
    QFontMetrics fm(m_font);

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;
    int baseline = y + fm.ascent();

    QString text = "@" + m_username;

    // Calculate selection
    int localSelStart = qMax(0, selStart - m_selectionStart);
    int localSelEnd = qMin(m_selectionCount, selEnd - m_selectionStart);

    // Draw background
    painter.fillRect(m_rect.x(), y, m_rect.width(), m_rect.height(),
                     QColor(191, 148, 255, 38));  // 15% opacity purple

    if (localSelStart < localSelEnd && localSelEnd > 0) {
        int selX1 = m_rect.x() + fm.horizontalAdvance(text.left(localSelStart));
        int selX2 = m_rect.x() + fm.horizontalAdvance(text.left(localSelEnd));
        painter.fillRect(selX1, y, selX2 - selX1, m_rect.height(), SELECTION_COLOR);
    }

    // Draw text
    painter.setPen(QColor("#bf94ff"));
    painter.drawText(m_rect.x() + 3, baseline, text);  // Small padding
}

int MentionLayoutElement::getMouseIndex(int x) const
{
    QFontMetrics fm(m_font);
    QString text = "@" + m_username;
    int relX = x - m_rect.x() - 3;  // Account for padding

    if (relX <= 0) return m_selectionStart;
    if (relX >= m_rect.width() - 6) return m_selectionStart + m_selectionCount;

    for (int i = 0; i <= text.length(); i++) {
        int charX = fm.horizontalAdvance(text.left(i));
        if (charX >= relX) {
            if (i > 0) {
                int prevX = fm.horizontalAdvance(text.left(i - 1));
                if (relX - prevX < charX - relX) {
                    return m_selectionStart + i - 1;
                }
            }
            return m_selectionStart + i;
        }
    }
    return m_selectionStart + m_selectionCount;
}

int MentionLayoutElement::getXFromIndex(int index) const
{
    int localIndex = index - m_selectionStart;
    QString text = "@" + m_username;
    localIndex = qBound(0, localIndex, text.length());
    QFontMetrics fm(m_font);
    return m_rect.x() + 3 + fm.horizontalAdvance(text.left(localIndex));
}

int MentionLayoutElement::calculateWidth(const QFontMetrics& fm) const
{
    return fm.horizontalAdvance("@" + m_username) + 6;  // Padding
}

// ============================================================================
// LinkLayoutElement
// ============================================================================

LinkLayoutElement::LinkLayoutElement(const QString& url, const QFont& font)
    : m_url(url)
    , m_font(font)
{
    m_selectionCount = url.length();
}

void LinkLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    painter.setFont(m_font);
    QFontMetrics fm(m_font);

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;
    int baseline = y + fm.ascent();

    // Calculate selection
    int localSelStart = qMax(0, selStart - m_selectionStart);
    int localSelEnd = qMin(m_selectionCount, selEnd - m_selectionStart);

    if (localSelStart < localSelEnd && localSelEnd > 0) {
        int selX1 = m_rect.x() + fm.horizontalAdvance(m_url.left(localSelStart));
        int selX2 = m_rect.x() + fm.horizontalAdvance(m_url.left(localSelEnd));
        painter.fillRect(selX1, y, selX2 - selX1, m_rect.height(), SELECTION_COLOR);
    }

    // Draw link text
    painter.setPen(QColor("#00b5f7"));
    painter.drawText(m_rect.x(), baseline, m_url);
}

int LinkLayoutElement::getMouseIndex(int x) const
{
    QFontMetrics fm(m_font);
    int relX = x - m_rect.x();

    if (relX <= 0) return m_selectionStart;
    if (relX >= m_rect.width()) return m_selectionStart + m_selectionCount;

    for (int i = 0; i <= m_url.length(); i++) {
        int charX = fm.horizontalAdvance(m_url.left(i));
        if (charX >= relX) {
            if (i > 0) {
                int prevX = fm.horizontalAdvance(m_url.left(i - 1));
                if (relX - prevX < charX - relX) {
                    return m_selectionStart + i - 1;
                }
            }
            return m_selectionStart + i;
        }
    }
    return m_selectionStart + m_selectionCount;
}

int LinkLayoutElement::getXFromIndex(int index) const
{
    int localIndex = index - m_selectionStart;
    localIndex = qBound(0, localIndex, m_url.length());
    QFontMetrics fm(m_font);
    return m_rect.x() + fm.horizontalAdvance(m_url.left(localIndex));
}

int LinkLayoutElement::calculateWidth(const QFontMetrics& fm) const
{
    return fm.horizontalAdvance(m_url);
}

// ============================================================================
// TimestampLayoutElement
// ============================================================================

TimestampLayoutElement::TimestampLayoutElement(const QString& text, const QFont& font)
    : m_text(text + " ")  // Include trailing space
    , m_font(font)
{
    m_selectionCount = m_text.length();
}

void TimestampLayoutElement::paint(QPainter& painter, int offsetY, int selStart, int selEnd)
{
    painter.setFont(m_font);
    QFontMetrics fm(m_font);

    // Center vertically within line height
    int yOffset = (m_lineHeight - m_rect.height()) / 2;
    int y = m_rect.y() + offsetY + yOffset;
    int baseline = y + fm.ascent();

    // Calculate selection within this element
    int localSelStart = qMax(0, selStart - m_selectionStart);
    int localSelEnd = qMin(m_selectionCount, selEnd - m_selectionStart);

    if (localSelStart < localSelEnd && localSelEnd > 0) {
        int selX1 = m_rect.x() + fm.horizontalAdvance(m_text.left(localSelStart));
        int selX2 = m_rect.x() + fm.horizontalAdvance(m_text.left(localSelEnd));
        painter.fillRect(selX1, y, selX2 - selX1, m_rect.height(), SELECTION_COLOR);
    }

    painter.setPen(QColor("#53535f"));
    painter.drawText(m_rect.x(), baseline, m_text);
}

int TimestampLayoutElement::getMouseIndex(int x) const
{
    QFontMetrics fm(m_font);
    int relX = x - m_rect.x();

    if (relX <= 0) return m_selectionStart;
    if (relX >= m_rect.width()) return m_selectionStart + m_selectionCount;

    for (int i = 0; i <= m_text.length(); i++) {
        int charX = fm.horizontalAdvance(m_text.left(i));
        if (charX >= relX) {
            if (i > 0) {
                int prevX = fm.horizontalAdvance(m_text.left(i - 1));
                if (relX - prevX < charX - relX) {
                    return m_selectionStart + i - 1;
                }
            }
            return m_selectionStart + i;
        }
    }
    return m_selectionStart + m_selectionCount;
}

int TimestampLayoutElement::getXFromIndex(int index) const
{
    int localIndex = index - m_selectionStart;
    localIndex = qBound(0, localIndex, m_text.length());
    QFontMetrics fm(m_font);
    return m_rect.x() + fm.horizontalAdvance(m_text.left(localIndex));
}

int TimestampLayoutElement::calculateWidth(const QFontMetrics& fm) const
{
    return fm.horizontalAdvance(m_text);
}
