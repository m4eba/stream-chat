#include "split_container.h"
#include "drop_highlight.h"
#include "services/chat_tab_manager.h"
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

bool SplitContainer::eventFilter(QObject* watched, QEvent* event)
{
    const auto type = event->type();
    if (type == QEvent::DragLeave) m_edgeHighlight->setZone(DropZone::None);
    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop)
        return QWidget::eventFilter(watched, event);

    auto* drop = static_cast<QDropEvent*>(event);  // Base of the enter and move events too
    const auto dragged = ViewDrag::read(drop->mimeData());
    if (!dragged) return QWidget::eventFilter(watched, event);

    auto* widget = static_cast<QWidget*>(watched);
    const DropZone zone = edgeZoneAt(widget->mapTo(this, drop->position().toPoint()));
    if (type == QEvent::Drop) {
        m_edgeHighlight->setZone(DropZone::None);
        if (zone == DropZone::None) return QWidget::eventFilter(watched, event);
        if (dropOnEdge(*dragged, zone)) drop->acceptProposedAction();
        else drop->ignore();
        return true;
    }

    if (zone != DropZone::None && m_edgeHighlight->zone() == DropZone::None) {
        // The pane below must not show its own zone as well. Not with sendEvent(): that makes Qt
        // forget the drop target, so the real leave and drop events would never arrive
        QDragLeaveEvent leave;
        watched->event(&leave);
    }
    m_edgeHighlight->setZone(zone);
    if (zone == DropZone::None) return QWidget::eventFilter(watched, event);
    drop->acceptProposedAction();
    return true;
}

bool SplitContainer::dropOnEdge(const DraggedView& dragged, DropZone zone)
{
    const bool isTab = ChatTabManager::instance()->tab(dragged.tabId);
    if (isTab && dragged.tabId == m_currentTabId) return false;

    const auto direction = zone == DropZone::Left || zone == DropZone::Right
        ? SplitDirection::Horizontal : SplitDirection::Vertical;
    const bool insertFirst = zone == DropZone::Left || zone == DropZone::Top;
    if (isTab) onTabMergeRequested({}, dragged.tabId, direction, insertFirst);
    else onPaneSplitRequested({}, direction, dragged, insertFirst);
    return true;
}
