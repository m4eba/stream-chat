#include "filter_window.h"
#include "filter_view.h"
#include "search_style.h"
#include "services/window_manager.h"
#include "ui/chat_window.h"
#include "ui/chat_widget.h"
#include "ui/split/chat_pane.h"
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QSizeGrip>
#include <QVBoxLayout>

namespace {

constexpr int HEADER_HEIGHT = 36;

} // namespace

QPointer<FilterWindow> FilterWindow::s_open;

void FilterWindow::open(QWidget* origin, const MessageQuery& query, const QPoint& globalPos, const ConnectionKey& chat)
{
    QWidget* window = origin->window();
    if (s_open && s_open->parentWidget() == window) {
        s_open->setChat(chat);
        s_open->m_view->setQuery(query);
        s_open->raise();
        return;
    }
    if (s_open) s_open->close();

    auto* filter = new FilterWindow(query, window);
    s_open = filter;
    filter->setChat(chat);
    const auto* screen = QGuiApplication::screenAt(globalPos);
    const QRect area = (screen ? screen : window->screen())->availableGeometry();
    const QPoint wanted = globalPos + QPoint(16, -HEADER_HEIGHT);
    filter->move(qBound(area.left(), wanted.x(), qMax(area.left(), area.right() - filter->width())),
                 qBound(area.top(), wanted.y(), qMax(area.top(), area.bottom() - filter->height())));
    filter->show();
}

FilterWindow::FilterWindow(const MessageQuery& query, QWidget* window)
    : QWidget(window, Qt::Tool | Qt::FramelessWindowHint)
{
    setObjectName("filterWindow");
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_StyledBackground);
    setMinimumSize(320, 280);
    resize(420, 440);
    setupUi(query);
    updateActions();
}

void FilterWindow::setupUi(const MessageQuery& query)
{
    setStyleSheet(QString("#filterWindow { background-color: #1f1f23; border: 1px solid #3f3f46; }") + COMPACT_CONTROLS_STYLE);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(12, 6, 6, 0);
    header->setSpacing(4);
    auto* icon = new QLabel(this);
    icon->setPixmap(QIcon(FILTER_ICON).pixmap(14, 14));
    header->addWidget(icon);
    header->addWidget(new QLabel("Filter", this), 1);
    const auto addToolButton = [&](const QString& name, const QString& text, const QString& tip, int width) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setProperty("tool", true);
        button->setFixedSize(width, 24);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tip);
        header->addWidget(button);
        return button;
    };
    auto* tabButton = addToolButton("filterOpenTab", "Open as tab", "Move this filter to a tab", 84);
    connect(tabButton, &QPushButton::clicked, this, [this]() {
        QueryView::open(this, m_view->query());
        close();
    });
    auto* windowButton = addToolButton("filterOpenWindow", "Open as window", "Move this filter to its own window", 104);
    connect(windowButton, &QPushButton::clicked, this, &FilterWindow::openAsWindow);
    auto* closeButton = addToolButton("filterClose", QString::fromUtf8("\u2715"), "Close (Esc)", 24);
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
    layout->addLayout(header);

    m_view = new FilterView(query, this);
    m_view->setDropsEnabled(false);
    connect(m_view, &PaneView::keyChanged, this, &FilterWindow::updateActions);
    connect(m_view, &FilterView::userFilterRequested, m_view, &QueryView::setQuery);
    layout->addWidget(m_view, 1);

    auto* actions = new QHBoxLayout();
    actions->setContentsMargins(10, 6, 4, 4);
    actions->setSpacing(6);
    const auto addAction = [&](const QString& name, const QString& text) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setProperty("compact", true);
        button->setCursor(Qt::PointingHandCursor);
        actions->addWidget(button);
        return button;
    };
    m_mentionButton = addAction("filterMention", "Mention");
    connect(m_mentionButton, &QPushButton::clicked, this, &FilterWindow::insertMention);
    m_copyButton = addAction("filterCopy", "Copy name");
    connect(m_copyButton, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(user()); });
    actions->addStretch();
    actions->addWidget(new QSizeGrip(this), 0, Qt::AlignBottom);
    layout->addLayout(actions);
}

void FilterWindow::setChat(const ConnectionKey& chat)
{
    m_chat = chat;
    updateActions();
}

void FilterWindow::updateActions()
{
    m_copyButton->setVisible(!user().isEmpty());
    m_mentionButton->setVisible(!user().isEmpty() && m_chat.accountId != 0);
}

QString FilterWindow::user() const
{
    const auto& users = m_view->query().users;
    return users.size() == 1 && !users.first().contains('*') ? users.first() : QString();
}

void FilterWindow::openAsWindow()
{
    const MessageQuery query = m_view->query();
    auto* window = WindowManager::instance()->createWindow(pos());
    window->resize(size());
    window->openView(query.view(), {});
    window->show();
    close();
}

void FilterWindow::insertMention()
{
    auto* pane = ChatPane::findVisible(m_chat, parentWidget());
    if (!pane) return;
    pane->window()->activateWindow();
    pane->chat()->insertMention(user());
}

void FilterWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) close();
    else QWidget::keyPressEvent(event);
}

void FilterWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || event->position().y() > HEADER_HEIGHT) return;
    m_dragging = true;
    m_dragOffset = event->globalPosition().toPoint() - pos();
}

void FilterWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging) move(event->globalPosition().toPoint() - m_dragOffset);
}

void FilterWindow::mouseReleaseEvent(QMouseEvent*)
{
    m_dragging = false;
}
