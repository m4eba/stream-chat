#include "split_pane.h"
#include "services/channel_store.h"
#include "services/chat_tab_manager.h"
#include "services/view_types.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

SplitPane::SplitPane(const QUuid& nodeId, const ViewKey& view, const QString& channelName, QWidget* parent)
    : QWidget(parent)
    , m_nodeId(nodeId)
    , m_view(view)
    , m_channelName(channelName)
    , m_header(new SplitPaneHeader(nodeId, view, channelName, this))
{
    setAcceptDrops(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_header);
    layout->addWidget(createWidget(), 1);

    connect(m_header, &SplitPaneHeader::closeRequested, this, [this]() { emit closeRequested(m_nodeId); });
    connect(m_header, &SplitPaneHeader::playRequested, this, [this]() { emit playRequested(m_view.channel, m_channelName); });
    connect(m_header, &SplitPaneHeader::dragCompletedWithMove, this, &SplitPane::dragCompletedWithMove);
    connect(m_header, &SplitPaneHeader::droppedOutside, this, &SplitPane::droppedOutside);
    if (ViewTypes::followsChannel(view)) followLiveStatus();
}

QWidget* SplitPane::createWidget()
{
    const auto* type = ViewTypes::find(m_view.type);
    if (!type || !type->create) {
        auto* label = new QLabel("This version of Stream Chat can't show this pane.", this);
        label->setObjectName("paneUnavailable");
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        label->setStyleSheet("color: #888888; font-size: 14px;");
        return label;
    }

    m_widget = type->create(m_view, m_channelName, this);
    m_header->addWidgets(m_widget->headerWidgets());
    m_header->addActions(m_widget->headerActions());
    m_header->setConnectionState(m_widget->connectionState());
    connect(m_widget, &PaneView::connectionStateChanged, m_header, &SplitPaneHeader::setConnectionState);
    connect(m_widget, &PaneView::closeRequested, this, [this]() { emit closeRequested(m_nodeId); });
    connect(m_widget, &PaneView::dropReceived, this, &SplitPane::handleDropWithZone);
    connect(m_widget, &PaneView::keyChanged, this, [this](const ViewKey& view) {
        m_view = view;
        m_header->setView(view);
        emit viewChanged(m_nodeId, view);
    });
    return m_widget;
}

void SplitPane::followLiveStatus()
{
    // The header follows the store for channels in the sidebar, others get it from the database and their chat
    const auto isInSidebar = [this]() {
        return ChannelStore::instance()->channel({m_view.channel.platform, m_view.channel.channelId}) != nullptr;
    };
    if (!isInSidebar()) m_header->setLive(ChatTabManager::instance()->isChannelLive(m_view.channel));
    connect(ChatTabManager::instance(), &ChatTabManager::channelInfoUpdated, this,
            [this, isInSidebar](int, const ConnectionKey& key, const QUrl&, bool isLive) {
        if (key == m_view.channel && !isInSidebar()) m_header->setLive(isLive);
    });
}

QString SplitPane::title() const
{
    return ViewTypes::title(m_view, m_channelName);
}

void SplitPane::setHeaderFloats(bool floats)
{
    if (m_widget && m_widget->hasControlsAtTop()) return;
    if (floats == m_headerFloats) return;
    m_headerFloats = floats;
    auto* column = static_cast<QVBoxLayout*>(layout());
    if (floats) {
        column->removeWidget(m_header);
        m_header->setGeometry(0, 0, width(), m_header->height());
    } else {
        column->insertWidget(0, m_header);
    }
    m_header->setVisible(!floats);
    if (m_widget) m_widget->showControls(!floats && m_widget->underMouse(), floats ? m_header->height() : 0);
}

void SplitPane::showHeader(bool isShown)
{
    // The view can show its controls by itself, so it's always told to hide them
    if (!m_headerFloats || (isShown && !m_header->isHidden())) return;
    m_header->setVisible(isShown);
    m_header->raise();
    if (m_widget) m_widget->showControls(isShown, m_header->height());
}

bool SplitPane::hasControlsAt(const QPoint& globalPos) const
{
    return (m_header->isVisible() && m_header->rect().contains(m_header->mapFromGlobal(globalPos)))
        || (m_widget && m_widget->hasControlsAt(globalPos));
}

void SplitPane::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_headerFloats) m_header->resize(width(), m_header->height());
}

DropZone SplitPane::detectDropZone(const QPoint& pos) const
{
    int w = width();
    int h = height();
    int edgeSize = qMin(w, h) / 4;

    if (pos.x() < edgeSize) return DropZone::Left;
    if (pos.x() > w - edgeSize) return DropZone::Right;
    if (pos.y() < edgeSize) return DropZone::Top;
    if (pos.y() > h - edgeSize) return DropZone::Bottom;

    return DropZone::Center;
}

void SplitPane::setDropZone(DropZone zone)
{
    if (zone == m_currentDropZone) return;
    m_currentDropZone = zone;
    update();
}

void SplitPane::dragEnterEvent(QDragEnterEvent* event)
{
    if (!ViewDrag::read(event->mimeData())) return;
    event->acceptProposedAction();
    setDropZone(detectDropZone(event->position().toPoint()));
}

void SplitPane::dragMoveEvent(QDragMoveEvent* event)
{
    setDropZone(detectDropZone(event->position().toPoint()));
    event->acceptProposedAction();
}

void SplitPane::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    setDropZone(DropZone::None);
}

void SplitPane::dropEvent(QDropEvent* event)
{
    handleDropWithZone(event, detectDropZone(event->position().toPoint()));
}

void SplitPane::handleDropWithZone(QDropEvent* event, DropZone zone)
{
    setDropZone(DropZone::None);
    const auto dragged = ViewDrag::read(event->mimeData());
    if (!dragged) return;

    // A pane knows where it comes from, a tab or a channel of the sidebar only what it shows
    const bool isSelfDrop = dragged->nodeId.isNull() ? dragged->view == m_view : dragged->nodeId == m_nodeId;
    if (isSelfDrop) return;

    if (zone == DropZone::Center) {
        emit replaceRequested(m_nodeId, *dragged);
    } else {
        const auto direction = zone == DropZone::Left || zone == DropZone::Right
            ? SplitDirection::Horizontal : SplitDirection::Vertical;
        const bool insertFirst = zone == DropZone::Left || zone == DropZone::Top;
        // Tabs bring all their panes, except those of chat windows, which the manager doesn't know
        if (ChatTabManager::instance()->tab(dragged->tabId))
            emit tabMergeRequested(m_nodeId, dragged->tabId, direction, insertFirst);
        else
            emit splitRequested(m_nodeId, direction, *dragged, insertFirst);
    }
    event->acceptProposedAction();
}

void SplitPane::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    if (m_currentDropZone == DropZone::None) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    int w = width();
    int h = height();
    QRect zoneRect;

    switch (m_currentDropZone) {
        case DropZone::Left:
            zoneRect = QRect(0, 0, w / 2, h);
            break;
        case DropZone::Right:
            zoneRect = QRect(w / 2, 0, w / 2, h);
            break;
        case DropZone::Top:
            zoneRect = QRect(0, 0, w, h / 2);
            break;
        case DropZone::Bottom:
            zoneRect = QRect(0, h / 2, w, h / 2);
            break;
        case DropZone::Center:
            zoneRect = rect();
            break;
        default:
            return;
    }

    QColor highlightColor(100, 149, 237, 120);
    painter.fillRect(zoneRect, highlightColor);
    painter.setPen(QPen(QColor(100, 149, 237), 2));
    painter.drawRect(zoneRect.adjusted(1, 1, -1, -1));
}
