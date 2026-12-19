#include "split_container.h"
#include <QDropEvent>

static constexpr int MIN_EDGE = 24;
static constexpr int MAX_EDGE = 48;

void SplitContainer::watchDrops(QWidget* pane)
{
    pane->installEventFilter(this);
    for (auto* child : pane->findChildren<QWidget*>())
        if (child->acceptDrops()) child->installEventFilter(this);
}

DropZone SplitContainer::edgeZoneAt(const QPoint& pos) const
{
    // A single pane already covers the whole area
    if (!isSplitMode() || !rect().contains(pos)) return DropZone::None;

    const int edgeX = qBound(MIN_EDGE, width() / 12, MAX_EDGE);
    const int edgeY = qBound(MIN_EDGE, height() / 12, MAX_EDGE);
    if (pos.y() < edgeY) return DropZone::Top;
    if (pos.y() >= height() - edgeY) return DropZone::Bottom;
    if (pos.x() < edgeX) return DropZone::Left;
    if (pos.x() >= width() - edgeX) return DropZone::Right;
    return DropZone::None;
}

void SplitContainer::setEdgeZone(DropZone zone)
{
    if (zone == m_edgeZone) return;
    m_edgeZone = zone;

    if (!m_edgeHighlight) {
        m_edgeHighlight = new QWidget(this);
        m_edgeHighlight->setObjectName("edgeDropHighlight");
        m_edgeHighlight->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_edgeHighlight->setStyleSheet("background-color: rgba(100, 149, 237, 120); border: 2px solid #6495ed;");
    }
    // Covers what the new pane will take
    QRect area = rect();
    if (zone == DropZone::Top) area.setHeight(height() / 2);
    if (zone == DropZone::Bottom) area.setTop(height() / 2);
    if (zone == DropZone::Left) area.setWidth(width() / 2);
    if (zone == DropZone::Right) area.setLeft(width() / 2);
    m_edgeHighlight->setGeometry(area);
    m_edgeHighlight->setVisible(zone != DropZone::None);
    m_edgeHighlight->raise();
}

bool SplitContainer::eventFilter(QObject* watched, QEvent* event)
{
    const auto type = event->type();
    if (type == QEvent::DragLeave) setEdgeZone(DropZone::None);
    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop)
        return QWidget::eventFilter(watched, event);

    auto* drop = static_cast<QDropEvent*>(event);  // Base of the enter and move events too
    ConnectionKey key;
    QString channelName;
    int sourceTabDbId;
    QUuid sourceNodeId;
    PaneContentType contentType;
    if (!SplitPane::extractDragData(drop->mimeData(), key, channelName, sourceTabDbId, sourceNodeId, contentType))
        return QWidget::eventFilter(watched, event);

    auto* widget = static_cast<QWidget*>(watched);
    const DropZone zone = edgeZoneAt(widget->mapTo(this, drop->position().toPoint()));
    if (type == QEvent::Drop) {
        setEdgeZone(DropZone::None);
        if (zone == DropZone::None) return QWidget::eventFilter(watched, event);
        if (dropOnEdge(drop->mimeData(), zone)) drop->acceptProposedAction();
        else drop->ignore();
        return true;
    }

    if (zone != DropZone::None && m_edgeZone == DropZone::None) {
        // The pane below must not show its own zone as well. Not with sendEvent(): that makes Qt
        // forget the drop target, so the real leave and drop events would never arrive
        QDragLeaveEvent leave;
        watched->event(&leave);
    }
    setEdgeZone(zone);
    if (zone == DropZone::None) return QWidget::eventFilter(watched, event);
    drop->acceptProposedAction();
    return true;
}

bool SplitContainer::dropOnEdge(const QMimeData* mimeData, DropZone zone)
{
    ConnectionKey key;
    QString channelName;
    int sourceTabDbId;
    QUuid sourceNodeId;
    PaneContentType contentType;
    if (!SplitPane::extractDragData(mimeData, key, channelName, sourceTabDbId, sourceNodeId, contentType)
        || (sourceTabDbId >= 0 && sourceTabDbId == m_currentTabId))
        return false;

    const auto direction = zone == DropZone::Left || zone == DropZone::Right
        ? SplitDirection::Horizontal : SplitDirection::Vertical;
    const bool insertFirst = zone == DropZone::Left || zone == DropZone::Top;
    if (sourceTabDbId >= 0) onTabMergeRequested({}, sourceTabDbId, direction, insertFirst);
    else onPaneSplitRequested({}, direction, key, channelName, insertFirst, sourceNodeId, contentType);
    return true;
}
