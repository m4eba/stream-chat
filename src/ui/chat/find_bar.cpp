#include "find_bar.h"
#include "chat_paint_view.h"
#include <QApplication>
#include <QCursor>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QShortcut>

namespace {

constexpr int MAX_WIDTH = 340;
constexpr int MARGIN = 8;
constexpr int SCROLL_BAR_WIDTH = 12;
constexpr int UPDATE_INTERVAL_MS = 200;

ChatPaintView* focusedList(QWidget* window)
{
    QWidget* focus = QApplication::focusWidget();
    if (!focus) focus = window->focusWidget() ? window->focusWidget() : window;
    // The nearest widget around the focus that has a list, usually the pane
    for (QWidget* widget = focus; widget; widget = widget->isWindow() ? nullptr : widget->parentWidget()) {
        QList<ChatPaintView*> lists;
        if (auto* list = qobject_cast<ChatPaintView*>(widget)) lists.append(list);
        lists += widget->findChildren<ChatPaintView*>();
        ChatPaintView* first = nullptr;
        for (auto* list : std::as_const(lists)) {
            if (!list->isVisible() || list->window() != widget->window()) continue;
            if (list->rect().contains(list->mapFromGlobal(QCursor::pos()))) return list;
            if (!first) first = list;
        }
        if (first) return first;
    }
    return nullptr;
}

} // namespace

void FindBar::addShortcut(QWidget* window)
{
    // Also works in floating tool windows of this window
    auto* shortcut = new QShortcut(QKeySequence::Find, window);
    connect(shortcut, &QShortcut::activated, window, [window]() { open(window); });
}

void FindBar::open(QWidget* window)
{
    auto* list = focusedList(window);
    if (!list) return;
    auto* bar = list->findChild<FindBar*>();
    if (!bar) bar = new FindBar(list);
    bar->activate();
}

FindBar::FindBar(ChatPaintView* view)
    : QWidget(view)
    , m_view(view)
{
    setObjectName("findBar");
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    setStyleSheet(R"(
        #findBar { background-color: #26262c; border: 1px solid #53535f; border-radius: 8px; }
        QLineEdit { background: transparent; border: none; color: #efeff1; padding: 0 4px; min-height: 24px; font-size: 13px; }
        QLabel { background: transparent; color: #adadb8; font-size: 12px; }
        QPushButton { background: transparent; border: none; border-radius: 4px; padding: 0; }
        QPushButton:hover { background-color: rgba(255, 255, 255, 0.12); }
    )");
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 5, 5, 5);
    layout->setSpacing(2);
    m_edit = new QLineEdit(this);
    m_edit->setObjectName("findEdit");
    m_edit->setPlaceholderText("Find in this view...");
    m_edit->setAcceptDrops(false);
    m_edit->installEventFilter(this);
    layout->addWidget(m_edit, 1);
    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName("findCount");
    layout->addWidget(m_countLabel);
    layout->addSpacing(4);
    const auto addButton = [&](const QString& name, const QString& icon, const QString& tip) {
        auto* button = new QPushButton(QIcon(icon), {}, this);
        button->setObjectName(name);
        button->setFixedSize(24, 24);
        button->setIconSize({14, 14});
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        layout->addWidget(button);
        return button;
    };
    m_olderButton = addButton("findOlder", ":/icons/chevron-up.svg", "Older (Enter)");
    m_newerButton = addButton("findNewer", ":/icons/chevron-down.svg", "Newer (Shift+Enter)");
    auto* closeButton = addButton("findClose", ":/icons/close.svg", "Close (Esc)");
    connect(m_olderButton, &QPushButton::clicked, this, [this]() { step(-1); });
    connect(m_newerButton, &QPushButton::clicked, this, [this]() { step(1); });
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);

    connect(m_edit, &QLineEdit::textChanged, this, [this]() { search(true); });
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(UPDATE_INTERVAL_MS);
    connect(&m_updateTimer, &QTimer::timeout, this, [this]() { search(false); });
    connect(view, &ChatPaintView::messagesChanged, this, [this]() {
        if (isVisible() && !m_updateTimer.isActive()) m_updateTimer.start();
    });
    connect(view, &ChatPaintView::controlsTopChanged, this, &FindBar::place);
    view->installEventFilter(this);
}

void FindBar::activate()
{
    if (!isVisible()) {
        m_previousFocus = QApplication::focusWidget();
        place();
        QWidget::show();
        search(false);
    }
    raise();
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
}

void FindBar::place()
{
    const int right = m_view->width() - SCROLL_BAR_WIDTH - MARGIN;
    const int width = qMin(MAX_WIDTH, right - MARGIN);
    setGeometry(right - width, m_view->controlsTop() + MARGIN, width, sizeHint().height());
}

void FindBar::search(bool jump)
{
    const auto found = m_view->findMessages(m_edit->text());
    m_found.clear();
    int nearest = -1;  // Newest one that isn't below the view
    for (const auto& message : found) {
        if (nearest < 0 || message.y < m_view->height()) nearest = m_found.size();
        m_found.append(message.id);
    }
    const int current = m_found.indexOf(m_current);
    show(current >= 0 ? current : nearest, jump);
}

void FindBar::step(int direction)
{
    if (m_found.isEmpty()) return;
    const int count = m_found.size();
    show((m_found.indexOf(m_current) + direction + count) % count, true);
}

void FindBar::show(int index, bool jump)
{
    m_current = index < 0 ? QString() : m_found[index];
    m_view->setFound(m_edit->text(), m_current);
    const QLocale locale;
    m_countLabel->setText(m_edit->text().isEmpty() ? QString() : m_found.isEmpty() ? "No matches"
        : QString("%1 of %2").arg(locale.toString(index + 1), locale.toString(m_found.size())));
    m_olderButton->setEnabled(!m_found.isEmpty());
    m_newerButton->setEnabled(!m_found.isEmpty());
    if (jump && index >= 0) m_view->bringIntoView(m_current, geometry().bottom() + MARGIN);
}

void FindBar::closeEvent(QCloseEvent* event)
{
    // Typing somewhere else by now, leave the focus there
    if (!m_edit->hasFocus()) m_previousFocus = QApplication::focusWidget();
    QWidget::closeEvent(event);
}

void FindBar::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (event->spontaneous() || !m_view->isVisible()) return;  // Only when the bar itself is closed
    m_current.clear();
    m_view->setFound({}, {});
    if (m_previousFocus) m_previousFocus->setFocus();
    else m_view->setFocus();
}

bool FindBar::eventFilter(QObject* object, QEvent* event)
{
    if (object == m_view && event->type() == QEvent::Resize) place();
    if (object == m_edit && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
            case Qt::Key_Return:
            case Qt::Key_Enter:
                step(key->modifiers() & Qt::ShiftModifier ? 1 : -1);
                return true;
            case Qt::Key_Up: step(-1); return true;
            case Qt::Key_Down: step(1); return true;
            case Qt::Key_Escape: close(); return true;
            default: break;
        }
    }
    return QWidget::eventFilter(object, event);
}
