#include "message_layout.h"
#include "message_layout_element.h"
#include "core/color_utils.h"
#include "services/image_cache.h"
#include "services/settings_manager.h"
#include <QFontMetrics>
#include <QGuiApplication>
#include <QIcon>

MessageLayout::MessageLayout(const ChatMessage& message)
    : m_message(message)
    , m_isDeleted(message.isDeleted())
{
}

MessageLayout::~MessageLayout()
{
    clearElements();
}

void MessageLayout::clearElements()
{
    qDeleteAll(m_elements);
    m_elements.clear();
}

QFont MessageLayout::getFont(bool bold) const
{
    QFont font = QGuiApplication::font();
    font.setPointSize(m_fontSize);
    if (bold) {
        font.setWeight(QFont::DemiBold);
    }
    return font;
}

void MessageLayout::layout(int width, int emoteSize, int fontSize, bool showTimestamp, bool showBadges)
{
    clearElements();

    // Ensure minimum width to prevent infinite loops
    m_layoutWidth = qMax(width, 100);
    m_emoteSize = emoteSize;
    m_fontSize = fontSize;
    m_showTimestamp = showTimestamp;
    m_showBadges = showBadges;

    // Reset layout state
    m_currentX = MARGIN_LEFT;
    m_currentY = MARGIN_TOP;
    m_lineHeight = 0;
    m_selectionIndex = 0;
    m_totalSelectionCount = 0;
    m_lineStartIndex = 0;

    QFont font = getFont();
    QFontMetrics fm(font);
    m_lineHeight = fm.height();  // Lines grow only if they contain an emote or badge

    // Build layout
    if (showTimestamp || !m_message.contextLabel().isEmpty()) {
        addTimestamp();
    }

    if (showBadges) {
        addBadges();
    }

    if (m_message.messageType() == MessageType::Speech) addSpeechIcon();
    else addUsername();
    addMessageContent();
    addTranslation();

    // Finalize the last line
    finalizeLine();

    // Finalize height
    m_height = m_currentY + m_lineHeight + MARGIN_BOTTOM + dividerHeight();
    m_totalSelectionCount = m_selectionIndex;
    m_needsLayout = false;
}

int MessageLayout::estimateHeight(const ChatMessage& message, int emoteSize, int fontSize)
{
    // Estimate height based on message content length
    // This avoids expensive font metrics calculations during initial load
    // Actual height will be calculated lazily when the message becomes visible

    QFont font = QGuiApplication::font();
    font.setPointSize(fontSize);
    int lineHeight = QFontMetrics(font).height();
    for (const MessageFragment& fragment : message.fragments()) {
        if (fragment.type == FragmentType::Emote) {
            lineHeight = qMax(lineHeight, emoteSize);
            break;
        }
    }

    // Estimate number of lines based on message length
    // Average ~60 chars per line for typical chat width
    int messageLength = message.rawContent().length();
    int estimatedLines = qMax(1, (messageLength + 59) / 60) + (message.translation().length() + 59) / 60;

    // Add margins and line spacing
    int height = MARGIN_TOP + MARGIN_BOTTOM + (lineHeight * estimatedLines) + (LINE_SPACING * (estimatedLines - 1));

    return height;
}

void MessageLayout::relayoutIfNeeded(int width)
{
    if (width != m_layoutWidth) {
        layout(width, m_emoteSize, m_fontSize, m_showTimestamp, m_showBadges);
    }
}

void MessageLayout::addElement(MessageLayoutElement* element)
{
    int elementWidth = element->rect().width();
    int maxX = m_layoutWidth - MARGIN_RIGHT;

    // Check if we need to wrap to next line
    if (m_currentX + elementWidth > maxX && m_currentX > MARGIN_LEFT) {
        finalizeLine();
        m_currentX = MARGIN_LEFT;
        m_currentY += m_lineHeight + LINE_SPACING;
        m_lineHeight = QFontMetrics(getFont()).height();
        m_lineStartIndex = m_elements.size();
    }

    // Set element position
    element->setPos(m_currentX, m_currentY);
    element->setSelectionStart(m_selectionIndex);

    m_elements.append(element);

    // Update position
    m_currentX += elementWidth + ELEMENT_SPACING;
    m_selectionIndex += element->selectionCount();

    // Track max line height
    m_lineHeight = qMax(m_lineHeight, element->rect().height());
}

void MessageLayout::finalizeLine()
{
    // Set line height on all elements in the current line for vertical centering
    for (int i = m_lineStartIndex; i < m_elements.size(); i++) {
        m_elements[i]->setLineHeight(m_lineHeight);
    }
}

void MessageLayout::newLine()
{
    finalizeLine();
    m_currentX = MARGIN_LEFT;
    m_currentY += m_lineHeight + LINE_SPACING;
    m_lineHeight = QFontMetrics(getFont()).height();
    m_lineStartIndex = m_elements.size();
}

QString MessageLayout::timeLabel(const QDateTime& time, bool withDate)
{
    const bool is12h = SettingsManager::instance()->timestampFormat() == TimestampFormat::Time12h;
    const QString text = time.toString(is12h ? "h:mm AP" : "HH:mm");
    if (!withDate) return text;
    const bool thisYear = time.date().year() == QDate::currentDate().year();
    return time.toString(thisYear ? "d MMM" : "d MMM yyyy") + " " + text;
}

void MessageLayout::addTimestamp()
{
    SettingsManager* settings = SettingsManager::instance();
    QDateTime timestamp = m_message.timestamp().toLocalTime();  // Kick sends UTC
    QString text = m_message.contextLabel();

    if (text.isEmpty()) switch (settings->timestampFormat()) {
        case TimestampFormat::Time12h:
            text = timestamp.toString("h:mm AP");
            break;
        case TimestampFormat::Time24h:
            text = timestamp.toString("HH:mm");
            break;
        case TimestampFormat::Relative: {
            qint64 secs = timestamp.secsTo(QDateTime::currentDateTime());
            if (secs < 60) text = QString("%1s").arg(secs);
            else if (secs < 3600) text = QString("%1m").arg(secs / 60);
            else if (secs < 86400) text = QString("%1h").arg(secs / 3600);
            else text = QString("%1d").arg(secs / 86400);
            break;
        }
        default:
            return;
    }

    if (text.isEmpty()) return;

    QFont font = getFont();
    QFontMetrics fm(font);

    auto* element = new TimestampLayoutElement(text, font);
    int width = element->calculateWidth(fm);
    element->setRect(QRect(0, 0, width, fm.height()));
    addElement(element);
}

void MessageLayout::addBadges()
{
    const QList<UserBadge>& badges = m_message.user().badges();
    int badgeSize = 18;
    bool hasBadges = false;

    for (const UserBadge& badge : badges) {
        if (!badge.isValid()) continue;

        auto* element = new BadgeLayoutElement(badge.id, badge.name, badge.imageUrl, badgeSize);

        // Try to load badge image if we have a valid URL
        if (!badge.imageUrl.isEmpty()) {
            QPixmap pixmap = ImageCache::instance()->getImage(badge.imageUrl);
            if (!pixmap.isNull()) {
                element->setPixmap(pixmap);
            }
        }

        addElement(element);
        m_currentX += 1;  // 1 pixel gap between badges
        hasBadges = true;
    }

    // Add small gap after badges before username
    if (hasBadges) {
        m_currentX += 3;  // Additional gap before username (total 4px from last badge)
    }
}

void MessageLayout::addUsername()
{
    const ChatUser& user = m_message.user();

    QString displayName = user.displayName();
    if (displayName.isEmpty()) {
        displayName = user.username();
    }

    QColor color = ColorUtils::usernameColor(user.color());

    bool withColon = (m_message.messageType() != MessageType::Action);
    QFont font = getFont(true);  // Bold
    QFontMetrics fm(font);

    auto* element = new UsernameLayoutElement(
        user.username(), displayName, color, font, withColon);
    int width = element->calculateWidth(fm);
    element->setRect(QRect(0, 0, width, fm.height()));
    addElement(element);
}

void MessageLayout::addSpeechIcon()
{
    static const QPixmap icon = QIcon(":/icons/microphone.svg").pixmap(2 * SPEECH_ICON_SIZE);
    auto* element = new BadgeLayoutElement("speech", "Said in the stream", {}, SPEECH_ICON_SIZE);
    element->setPixmap(icon);
    addElement(element);
    m_currentX += 4;
}

void MessageLayout::addMessageContent()
{
    const ChatUser& user = m_message.user();
    QColor textColor;

    if (m_message.messageType() == MessageType::Action) {
        textColor = ColorUtils::usernameColor(user.color());
    } else {
        textColor = m_isDeleted ? QColor("#53535f") : QColor("#efeff1");
    }

    QFont font = getFont();
    QFontMetrics fm(font);
    int maxX = m_layoutWidth - MARGIN_RIGHT;

    const auto& fragments = m_message.fragments();
    for (auto it = fragments.begin(); it != fragments.end(); ++it) {
        const MessageFragment& fragment = *it;
        switch (fragment.type) {
            case FragmentType::Text: {
                addText(fragment.text, textColor, font);
                break;
            }

            case FragmentType::Emote: {
                QUrl emoteUrl = fragment.emote.bestUrl(m_emoteSize);

                auto* element = new EmoteLayoutElement(
                    fragment.emote.code(),
                    emoteUrl,
                    m_emoteSize,
                    fragment.emote.isAnimated());

                // Set initial width based on emote dimensions if available
                if (fragment.emote.hasDimensions()) {
                    int emoteWidth = fragment.emote.widthForHeight(m_emoteSize);
                    element->setRect(QRect(0, 0, emoteWidth, m_emoteSize));
                }

                // Try to load emote image from cache
                QPixmap pixmap = ImageCache::instance()->getImage(emoteUrl);
                if (!pixmap.isNull()) {
                    element->setPixmap(pixmap);
                }

                addElement(element);

                // Add space after emote
                auto* space = new TextLayoutElement(" ", textColor, font, false);
                space->setRect(QRect(0, 0, fm.horizontalAdvance(" "), fm.height()));
                addElement(space);
                break;
            }

            case FragmentType::Mention: {
                auto* element = new MentionLayoutElement(fragment.text, font);
                int width = element->calculateWidth(fm);
                element->setRect(QRect(0, 0, width, fm.height()));
                addElement(element);

                // Add space after mention, unless punctuation follows as in "@user,"
                const auto next = std::next(it);
                if (next != fragments.end() && next->type == FragmentType::Text &&
                    !next->text.startsWith(' ')) break;
                auto* space = new TextLayoutElement(" ", textColor, font, false);
                space->setRect(QRect(0, 0, fm.horizontalAdvance(" "), fm.height()));
                addElement(space);
                break;
            }

            case FragmentType::Link: {
                auto* element = new LinkLayoutElement(fragment.url, font);
                int width = element->calculateWidth(fm);

                // Check if link fits
                if (m_currentX + width > maxX && m_currentX > MARGIN_LEFT) {
                    newLine();
                }

                element->setRect(QRect(0, 0, width, fm.height()));
                addElement(element);

                // Add space after link
                auto* space = new TextLayoutElement(" ", textColor, font, false);
                space->setRect(QRect(0, 0, fm.horizontalAdvance(" "), fm.height()));
                addElement(space);
                break;
            }
        }
    }
}

void MessageLayout::addText(const QString& text, const QColor& color, const QFont& font)
{
    QFontMetrics fm(font);
    int maxX = m_layoutWidth - MARGIN_RIGHT;

    // Split text into words for wrapping
    QStringList words = text.split(' ', Qt::SkipEmptyParts);
    bool endsWithSpace = text.endsWith(' ');
    for (int i = 0; i < words.size(); i++) {
        QString word = words[i];
        if (i < words.size() - 1 || endsWithSpace) {
            word += " ";  // Add space back, including for last word if original had trailing space
        }

        int wordWidth = fm.horizontalAdvance(word);

        // Check if word fits on current line
        if (m_currentX + wordWidth > maxX && m_currentX > MARGIN_LEFT) {
            // Word doesn't fit, check if it's too long for any line
            if (wordWidth > maxX - MARGIN_LEFT) {
                // Break the word
                QString remaining = word;
                int safetyCounter = 0;
                while (!remaining.isEmpty() && safetyCounter < 1000) {
                    safetyCounter++;
                    int fitChars = 0;
                    int availableWidth = maxX - m_currentX;

                    // Ensure at least 1 character fits
                    if (availableWidth < fm.horizontalAdvance(remaining.left(1))) {
                        newLine();
                        availableWidth = maxX - m_currentX;
                    }

                    for (int j = 1; j <= remaining.length(); j++) {
                        if (fm.horizontalAdvance(remaining.left(j)) <= availableWidth) {
                            fitChars = j;
                        } else {
                            break;
                        }
                    }

                    // Always fit at least 1 character to make progress
                    if (fitChars == 0) {
                        fitChars = 1;
                    }

                    QString part = remaining.left(fitChars);
                    remaining = remaining.mid(fitChars);

                    auto* element = new TextLayoutElement(part, color, font, m_isDeleted);
                    element->setRect(QRect(0, 0, fm.horizontalAdvance(part), fm.height()));
                    addElement(element);

                    if (!remaining.isEmpty()) {
                        newLine();
                    }
                }
            } else {
                newLine();
                auto* element = new TextLayoutElement(word, color, font, m_isDeleted);
                element->setRect(QRect(0, 0, wordWidth, fm.height()));
                addElement(element);
            }
        } else {
            auto* element = new TextLayoutElement(word, color, font, m_isDeleted);
            element->setRect(QRect(0, 0, wordWidth, fm.height()));
            addElement(element);
        }
    }
}

void MessageLayout::addTranslation()
{
    if (m_message.translation().isEmpty()) return;

    newLine();
    addText("→ " + m_message.translation(), QColor(m_isDeleted ? "#53535f" : "#a9a3c9"), getFont());
}

void MessageLayout::paint(QPainter& painter, int y, int selectionStart, int selectionEnd)
{
    painter.save();
    if (m_message.isRestored()) painter.setOpacity(RESTORED_OPACITY);

    // Draw background for special messages
    if (isHighlighted()) {
        painter.fillRect(0, y, m_layoutWidth, m_height, ColorUtils::HIGHLIGHT_TINT);
        painter.fillRect(0, y, 3, m_height, QColor("#9147ff"));
    } else if (isSubscription()) {
        painter.fillRect(0, y, m_layoutWidth, m_height, ColorUtils::SUBSCRIPTION_TINT);
        painter.fillRect(0, y, 3, m_height, QColor("#9147ff"));
    } else if (isRaid()) {
        painter.fillRect(0, y, m_layoutWidth, m_height, ColorUtils::RAID_TINT);
        painter.fillRect(0, y, 3, m_height, QColor("#ff6b6b"));
    }

    // Paint all elements
    for (MessageLayoutElement* element : m_elements) {
        element->paint(painter, y, selectionStart, selectionEnd);
    }
    painter.restore();

    if (m_message.isLastRestored()) paintDivider(painter, y + m_height - dividerHeight());
}

int MessageLayout::dividerHeight() const
{
    return m_message.isLastRestored() ? QFontMetrics(getFont()).height() + 2 * DIVIDER_MARGIN : 0;
}

void MessageLayout::paintDivider(QPainter& painter, int y) const
{
    const QDateTime last = m_message.timestamp().toLocalTime();
    const bool is12h = SettingsManager::instance()->timestampFormat() == TimestampFormat::Time12h;
    QString until = last.toString(is12h ? "h:mm AP" : "HH:mm");
    if (last.date() != QDate::currentDate()) until.prepend(last.toString("d MMM yyyy, "));
    const QString text = QString("Earlier messages, until %1").arg(until);

    const QFont font = getFont();
    const int textWidth = QFontMetrics(font).horizontalAdvance(text);
    const QRect area(MARGIN_LEFT, y, m_layoutWidth - MARGIN_LEFT - MARGIN_RIGHT, dividerHeight());
    const int lineWidth = (area.width() - textWidth) / 2 - DIVIDER_MARGIN;

    painter.save();
    if (lineWidth > 0) {
        const int lineY = area.center().y();
        painter.fillRect(area.left(), lineY, lineWidth, 1, QColor("#3a3a40"));
        painter.fillRect(area.right() - lineWidth + 1, lineY, lineWidth, 1, QColor("#3a3a40"));
    }
    painter.setFont(font);
    painter.setPen(QColor("#adadb8"));
    painter.drawText(area, Qt::AlignCenter, text);
    painter.restore();
}

QString MessageLayout::getSelectedText(int startIndex, int endIndex) const
{
    QString result;

    for (MessageLayoutElement* element : m_elements) {
        int elemStart = element->selectionStart();
        int elemEnd = elemStart + element->selectionCount();

        // Check if element overlaps with selection
        if (elemEnd > startIndex && elemStart < endIndex) {
            result += element->getCopyText();
        }
    }

    return result;
}

bool MessageLayout::contains(const QString& text) const
{
    const ChatUser user = m_message.user();
    return m_message.rawContent().contains(text, Qt::CaseInsensitive) ||
           m_message.translation().contains(text, Qt::CaseInsensitive) ||
           user.displayName().contains(text, Qt::CaseInsensitive) ||
           user.username().contains(text, Qt::CaseInsensitive);
}

QList<QRect> MessageLayout::findText(const QString& text) const
{
    if (text.isEmpty()) return {};
    struct Part {
        const MessageLayoutElement* element;
        int start;
        int end;
    };
    QString shown;
    QList<Part> parts;
    for (const auto* element : m_elements) {
        if (dynamic_cast<const TimestampLayoutElement*>(element)) continue;
        const int start = shown.size();
        shown += element->getCopyText();
        parts.append({element, start, int(shown.size())});
    }

    QList<QRect> rects;
    for (int at = shown.indexOf(text, 0, Qt::CaseInsensitive); at >= 0;
         at = shown.indexOf(text, at + text.size(), Qt::CaseInsensitive)) {
        for (const Part& part : parts) {
            const int from = qMax(at, part.start), to = qMin(at + int(text.size()), part.end);
            if (from >= to) continue;
            QRect rect = part.element->rect();
            rect.translate(0, (part.element->lineHeight() - rect.height()) / 2);
            // An emote is one character, so it is marked as a whole
            if (part.element->selectionCount() == part.end - part.start) {
                const int first = part.element->selectionStart() - part.start;
                rect.setLeft(part.element->getXFromIndex(first + from));
                rect.setRight(part.element->getXFromIndex(first + to) - 1);
            }
            rects.append(rect);
        }
    }
    return rects;
}

MessageLayoutElement* MessageLayout::elementAt(int x, int y) const
{
    for (MessageLayoutElement* element : m_elements) {
        QRect rect = element->rect();
        rect.moveTop(rect.top());  // Relative to message
        if (rect.contains(x, y)) {
            return element;
        }
    }
    return nullptr;
}

int MessageLayout::getSelectionIndex(int x, int y) const
{
    // Find the element at this position
    for (MessageLayoutElement* element : m_elements) {
        QRect rect = element->rect();
        if (y >= rect.top() && y < rect.bottom()) {
            if (x < rect.left()) {
                return element->selectionStart();
            }
            if (x < rect.right()) {
                return element->getMouseIndex(x);
            }
        }
    }

    // If past all elements, return end
    if (!m_elements.isEmpty()) {
        auto* last = m_elements.last();
        return last->selectionStart() + last->selectionCount();
    }

    return 0;
}

QList<MessageLayoutElement*> MessageLayout::emoteElements() const
{
    QList<MessageLayoutElement*> result;
    for (MessageLayoutElement* element : m_elements) {
        auto* emote = dynamic_cast<EmoteLayoutElement*>(element);
        if (emote) {
            result.append(emote);
        }
    }
    return result;
}

QList<MessageLayoutElement*> MessageLayout::badgeElements() const
{
    QList<MessageLayoutElement*> result;
    for (MessageLayoutElement* element : m_elements) {
        auto* badge = dynamic_cast<BadgeLayoutElement*>(element);
        if (badge) {
            result.append(badge);
        }
    }
    return result;
}

bool MessageLayout::isHighlighted() const
{
    return m_message.isHighlighted();
}

bool MessageLayout::isSubscription() const
{
    return m_message.messageType() == MessageType::Subscription;
}

bool MessageLayout::isRaid() const
{
    return m_message.messageType() == MessageType::Raid;
}

void MessageLayout::setDeleted(bool deleted)
{
    if (m_isDeleted != deleted) {
        m_isDeleted = deleted;
        // Re-layout to update text colors
        layout(m_layoutWidth, m_emoteSize, m_fontSize, m_showTimestamp, m_showBadges);
    }
}
