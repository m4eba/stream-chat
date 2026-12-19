#include "search_bar.h"
#include "services/chat_connection_manager.h"
#include "services/chat_log_search.h"
#include "services/live_filters.h"
#include <QKeyEvent>
#include <QListWidget>
#include <QPainter>
#include <QSet>
#include <QStyledItemDelegate>
#include <algorithm>

namespace {

constexpr int HINT_ROLE = Qt::UserRole;
constexpr int MAX_LIST_HEIGHT = 300;
constexpr int MAX_NAMES = 8;

struct Choice {
    const char* key;
    const char* hint;
};
constexpr Choice MODIFIERS[] = {
    {"from", "messages this user wrote"},
    {"mentions", "messages that contain @name"},
    {"in", "only this channel"},
    {"type", "only chat, or only speech of the stream"},
    {"during", "today, 7d, 2026-03 or 2026-03-01"},
    {"after", "from this day on"},
    {"before", "earlier than this day"},
};
constexpr Choice TYPES[] = {{"speech", "said in the stream"}, {"chat", "written in the chat"}};
constexpr Choice PERIODS[] = {
    {"today", ""}, {"yesterday", ""}, {"24h", "24 hours"}, {"7d", "7 days"}, {"30d", "30 days"},
};

bool isDate(const QString& key) { return key == "after" || key == "before" || key == "during"; }
bool isOnlyForSearch(const QString& key) { return isDate(key) || key == "type"; }

// Draws the hint behind the text, in a quieter color
class SuggestionDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        const QString text = index.data().toString();
        const int textWidth = text.isEmpty() ? 0 : option.fontMetrics.horizontalAdvance(text) + 12;
        const QRect rect = option.rect.adjusted(9 + textWidth, 0, -8, 0);
        painter->save();
        painter->setFont(option.font);
        painter->setPen(option.state & QStyle::State_Selected ? QColor("#e4d7ff") : QColor("#8b8b95"));
        painter->drawText(rect, Qt::AlignVCenter | Qt::AlignLeft,
                          option.fontMetrics.elidedText(index.data(HINT_ROLE).toString(), Qt::ElideRight, rect.width()));
        painter->restore();
    }
};

} // namespace

SearchBar::SearchBar(const MessageQuery& query, QWidget* parent)
    : QLineEdit(query.input, parent)
    , m_kind(query.kind)
    , m_pane(parent)
    , m_list(new QListWidget(parent))
{
    setPlaceholderText(isFilter() ? "Filter open chats..." : "Search saved chat...");
    setClearButtonEnabled(true);
    // Dragged tabs and panes carry their name as text. Without this the bar would take it
    // instead of letting the pane split.
    setAcceptDrops(false);

    m_list->setObjectName("searchSuggestions");
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setMouseTracking(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setItemDelegate(new SuggestionDelegate(m_list));
    m_list->hide();
    connect(m_list, &QListWidget::itemClicked, this, &SearchBar::pick);
    connect(m_list, &QListWidget::itemEntered, m_list, [this](QListWidgetItem* item) {
        if (item->flags() & Qt::ItemIsSelectable) m_list->setCurrentItem(item);
    });
    connect(this, &QLineEdit::textEdited, this, &SearchBar::showSuggestions);
}

MessageQuery::Token SearchBar::currentToken() const
{
    for (const auto& token : MessageQuery::tokens(text()))
        if (token.start <= cursorPosition() && cursorPosition() <= token.end) return token;
    return {cursorPosition(), cursorPosition(), {}, {}};
}

bool SearchBar::isTypingModifier() const { return !currentToken().key.isEmpty(); }

QList<SearchBar::Suggestion> SearchBar::suggestions(const MessageQuery::Token& token) const
{
    QList<Suggestion> list;
    const QString typed = token.value;
    if (token.key.isEmpty()) {
        const MessageQuery query(text());
        const bool quoted = text().mid(token.start, 1) == "\"" && token.end > token.start;
        for (const auto& modifier : MODIFIERS) {
            const QString key = modifier.key;
            if (isFilter() && isOnlyForSearch(key)) continue;
            const bool used = (key == "after" && !query.after.isEmpty()) ||
                              (key == "before" && !query.before.isEmpty()) ||
                              (key == "during" && !query.during.isEmpty());
            if (!quoted && !used && key.startsWith(typed, Qt::CaseInsensitive)) list.append({key + ":", modifier.hint});
        }
    } else if (token.key == "in") {
        list = channelSuggestions(typed);
    } else if (isOnlyForSearch(token.key) && isFilter()) {
        list.append(Suggestion{{}, QString(isDate(token.key) ? "Dates" : "Types") + " only work in the search of saved chat"});
    } else if (token.key == "type") {
        for (const auto& type : TYPES)
            if (QString(type.key).startsWith(typed, Qt::CaseInsensitive)) list.append({token.key + ":" + type.key, type.hint});
        if (list.isEmpty()) list.append(Suggestion{{}, "Either speech or chat"});
    } else if (isDate(token.key)) {
        for (const auto& period : PERIODS) {
            QString hint = period.hint;
            if (!hint.isEmpty()) hint = token.key == "during" ? "last " + hint : hint + " ago";
            if (QString(period.key).startsWith(typed, Qt::CaseInsensitive))
                list.append({token.key + ":" + period.key, hint});
        }
        if (!MessageQuery::parsePeriod(typed, QDateTime::currentDateTime()))
            list.append(Suggestion{{}, "or a date like 2026-03-01, 2026-03 or 2026-03-01T14:30"});
    } else {
        list = userSuggestions(token);
    }
    return list;
}

// The saved chat has no list of names, but a filter only needs those that are in memory
QList<SearchBar::Suggestion> SearchBar::userSuggestions(const MessageQuery::Token& token) const
{
    const QString typed = token.value.startsWith('@') ? token.value.mid(1) : token.value;
    if (typed.contains('*')) return {};
    QList<Suggestion> first, others;
    bool isKnown = false;
    if (isFilter()) {
        QSet<QString> seen;
        auto* connections = ChatConnectionManager::instance();
        for (const auto& chat : LiveFilters::chats(MessageQuery(text()))) {
            for (const auto& message : connections->messages(chat)) {
                const ChatUser user = message.user();
                const QString login = user.username();
                if (login.isEmpty() || user.id() == "system" || seen.contains(login.toLower())) continue;
                const bool sameName = user.displayName().compare(login, Qt::CaseInsensitive) == 0;
                if (!login.contains(typed, Qt::CaseInsensitive) &&
                    !user.displayName().contains(typed, Qt::CaseInsensitive)) continue;
                seen.insert(login.toLower());
                const Suggestion name{MessageQuery::modifier(token.key, sameName ? user.displayName() : login),
                                      sameName ? LiveFilters::channel(chat).name : user.displayName()};
                if (login.compare(typed, Qt::CaseInsensitive) == 0) {
                    first.prepend(name);
                    isKnown = true;
                } else {
                    (login.startsWith(typed, Qt::CaseInsensitive) ? first : others).append(name);
                }
            }
        }
    }
    const auto byName = [](const Suggestion& a, const Suggestion& b) { return a.text.compare(b.text, Qt::CaseInsensitive) < 0; };
    std::sort(first.begin() + (isKnown ? 1 : 0), first.end(), byName);
    std::sort(others.begin(), others.end(), byName);
    auto list = (first + others).mid(0, MAX_NAMES);
    if (typed.isEmpty()) {
        if (list.isEmpty()) list.append(Suggestion{{}, "Type a username or a part of it"});
        return list;
    }
    if (!isKnown) list.append({MessageQuery::modifier(token.key, typed), token.key == "from" ? "this user only" : "this name only"});
    list.append({MessageQuery::modifier(token.key, "*" + typed + "*"), "every name containing \"" + typed + "\""});
    return list;
}

QList<SearchBar::Suggestion> SearchBar::channelSuggestions(const QString& typed) const
{
    QList<Suggestion> first, others;
    for (const auto& channel : m_channels) {
        const QString name = channelModifierValue(channel, m_channels);
        if (!name.contains(typed, Qt::CaseInsensitive)) continue;
        auto& list = channel.name.startsWith(typed, Qt::CaseInsensitive) ? first : others;
        list.append({MessageQuery::modifier("in", name), platformDisplayName(channel.platform)});
    }
    if (first.isEmpty() && others.isEmpty()) 
        return {Suggestion{{}, isFilter() ? "No open chat with this name" : "No saved channel with this name"}};
    return first + others;
}

void SearchBar::showSuggestions()
{
    if (!m_list->isVisible())
        m_channels = isFilter() ? LiveFilters::openChannels() : loggedChannels(LogPaths::fromSettings());
    m_list->clear();
    const auto token = currentToken();
    for (const auto& suggestion : suggestions(token)) {
        auto* item = new QListWidgetItem(suggestion.text, m_list);
        item->setData(HINT_ROLE, suggestion.hint);
        if (suggestion.text.isEmpty()) item->setFlags(Qt::NoItemFlags);
    }
    // Return takes the first value, but searches if only a word was typed
    if (!token.key.isEmpty() && !token.value.isEmpty() && m_list->count() > 0 && !m_list->item(0)->text().isEmpty())
        m_list->setCurrentRow(0);
    m_list->setVisible(m_list->count() > 0);
    placeList();
}

void SearchBar::placeList()
{
    if (!m_list->isVisible()) return;
    const QPoint below = mapTo(m_pane, QPoint(0, height() + 2));
    int wanted = 2 * m_list->frameWidth();
    for (int row = 0; row < m_list->count(); ++row) wanted += m_list->sizeHintForRow(row);
    m_list->setGeometry(below.x(), below.y(), width(),
                        qMax(0, qMin(wanted, qMin(MAX_LIST_HEIGHT, m_pane->height() - below.y()))));
    m_list->raise();
}

void SearchBar::moveSelection(int step)
{
    const int row = m_list->currentRow() < 0 ? (step > 0 ? 0 : m_list->count() - 1) : m_list->currentRow() + step;
    if (row >= 0 && row < m_list->count() && m_list->item(row)->flags() & Qt::ItemIsSelectable)
        m_list->setCurrentRow(row);
}

void SearchBar::pick(const QListWidgetItem* item)
{
    if (!item || item->text().isEmpty()) return;
    const QString picked = item->text();  // The item goes away with the next text
    const auto token = currentToken();
    if (token.key.isEmpty()) {
        // At the end, as a modifier takes the word behind it as its value
        QString rest = text().remove(token.start, token.end - token.start).simplified();
        if (!rest.isEmpty()) rest += ' ';
        setText(rest + picked);
        showSuggestions();
        return;
    }
    const QString rest = text().mid(token.end).trimmed();
    const QString start = text().left(token.start) + picked + ' ';
    setText(start + rest);
    setCursorPosition(start.size());
    m_list->hide();
    emit searchRequested();
}

bool SearchBar::event(QEvent* event)
{
    // Before Tab moves the focus
    if (event->type() == QEvent::KeyPress && m_list->isVisible() && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Tab) {
        pick(m_list->currentItem() ? m_list->currentItem() : m_list->item(0));
        return true;
    }
    return QLineEdit::event(event);
}

void SearchBar::keyPressEvent(QKeyEvent* event)
{
    const bool open = m_list->isVisible();
    switch (event->key()) {
        case Qt::Key_Down:
            if (open) moveSelection(1); else showSuggestions();
            return;
        case Qt::Key_Up:
            if (open) moveSelection(-1);
            return;
        case Qt::Key_Escape:
            if (!open) break;
            m_list->hide();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (open && m_list->currentItem()) {
                pick(m_list->currentItem());
            } else {
                m_list->hide();
                emit searchRequested();
            }
            return;
        default: break;
    }
    QLineEdit::keyPressEvent(event);
    if (open && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) showSuggestions();
}

void SearchBar::mousePressEvent(QMouseEvent* event)
{
    QLineEdit::mousePressEvent(event);
    if (event->button() == Qt::LeftButton) showSuggestions();
}

void SearchBar::focusInEvent(QFocusEvent* event)
{
    QLineEdit::focusInEvent(event);
    if (event->reason() != Qt::PopupFocusReason && event->reason() != Qt::ActiveWindowFocusReason) showSuggestions();
}

void SearchBar::focusOutEvent(QFocusEvent* event)
{
    QLineEdit::focusOutEvent(event);
    m_list->hide();
}

void SearchBar::moveEvent(QMoveEvent* event) { QLineEdit::moveEvent(event); placeList(); }

void SearchBar::resizeEvent(QResizeEvent* event) { QLineEdit::resizeEvent(event); placeList(); }

void SearchBar::paintEvent(QPaintEvent* event)
{
    QLineEdit::paintEvent(event);
    // Tints the modifiers. The text may be scrolled, so measure from the cursor, which is in the
    // middle of its rectangle.
    const QRect cursor = cursorRect();
    const int cursorX = cursor.x() + 5;
    const auto xOf = [&](int position) {
        return cursorX + fontMetrics().horizontalAdvance(text().left(position)) -
               fontMetrics().horizontalAdvance(text().left(cursorPosition()));
    };
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(rect().adjusted(8, 0, isClearButtonEnabled() && !text().isEmpty() ? -28 : -8, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(145, 71, 255, 70));
    for (const auto& token : MessageQuery::tokens(text())) {
        if (token.key.isEmpty()) continue;
        const int left = xOf(token.start);
        painter.drawRoundedRect(QRect(left, cursor.y(), xOf(token.end) - left, cursor.height()), 3, 3);
    }
}
