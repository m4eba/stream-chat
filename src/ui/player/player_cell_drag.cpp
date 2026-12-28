#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "player_drag_data.h"
#include "services/settings_manager.h"
#include "ui/split/view_drag.h"
#include "ui/tear_off_drag.h"
#include "vod/vod_session.h"
#include "vod/vod_views.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QStyle>
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QIcon>

bool PlayerCellWidget::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == m_volumeBox && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
        m_isAtVolume = event->type() == QEvent::Enter;
        fitControls();
    }

    // Handle drag from channel label
    if (obj == m_channelLabel) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                m_dragStartPos = mouseEvent->pos();
                mouseEvent->accept();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->buttons() & Qt::LeftButton) {
                int distance = (mouseEvent->pos() - m_dragStartPos).manhattanLength();
                if (distance >= QApplication::startDragDistance()) {
                    // Start drag
                    QDrag* drag = new QDrag(this);
                    QMimeData* mimeData = new QMimeData;

                    // Without an account: playing the video doesn't need one
                    const ViewKey view = m_vod ? VodViews::player(m_platform, m_channel.id(), m_vod->vod().id)
                                               : ViewKey::video({m_platform, m_channel.id(), 0});
                    ViewDrag::write(mimeData, {view, m_channel.displayName()});
                    drag->setMimeData(mimeData);

                    m_channelLabel->setCursor(Qt::ClosedHandCursor);
                    const DragEnd end = execTearOffDrag(drag);
                    m_channelLabel->setCursor(Qt::OpenHandCursor);

                    // If dropped on a valid target, emit signal to remove this cell
                    if (end == DragEnd::Moved) {
                        qCDebug(lcPlayer) << "[Player] Drag completed with MoveAction, emitting draggedOut";
                        emit draggedOut();
                    } else if (end == DragEnd::Outside) {
                        emit droppedOutside(QCursor::pos());
                    }
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void PlayerCellWidget::dragEnterEvent(QDragEnterEvent* event)
{
    // In embedded mode, let the parent SplitPane handle drops
    if (m_embedded) {
        event->ignore();
        return;
    }

    if (acceptPlayerCopy(event)) {
        updateDropZoneOverlay(event->position().toPoint());
    }
}

void PlayerCellWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (m_embedded) {
        event->ignore();
        return;
    }

    if (acceptPlayerCopy(event)) {
        updateDropZoneOverlay(event->position().toPoint());
    }
}

void PlayerCellWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event)
    hideDropZoneOverlay();
}

void PlayerCellWidget::dropEvent(QDropEvent* event)
{
    hideDropZoneOverlay();

    const auto video = PlayedVideo::fromDrag(event->mimeData());
    if (!m_parentWindow || !video || event->source() == this || !acceptPlayerCopy(event)) {
        event->ignore();
        return;
    }

    const auto platform = video->channel.platform();

    DropZone zone = dropZoneAt(event->position().toPoint());
    qCDebug(lcPlayer) << "[Player] Drop zone:" << static_cast<int>(zone) << "for" << video->channel.name();

    switch (zone) {
        case DropZone::Right:
            m_parentWindow->expandRight(*video, platform);
            break;
        case DropZone::Bottom:
            m_parentWindow->expandBottom(*video, platform);
            break;
        case DropZone::Left:
            m_parentWindow->expandLeft(*video, platform);
            break;
        case DropZone::Top:
            m_parentWindow->expandTop(*video, platform);
            break;
        case DropZone::Replace:
        default:
            m_parentWindow->replaceStream(m_gridRow, m_gridCol, *video, platform);
            break;
    }

    acceptPlayerCopy(event);
}

PlayerCellWidget::DropZone PlayerCellWidget::dropZoneAt(const QPoint& pos) const
{
    const int w = width();
    const int h = height();
    const int zoneSize = DROP_ZONE_SIZE;
    const int margin = 10;

    // Left zone: left edge (only if on left grid edge)
    if (m_gridCol == 0) {
        QRect leftZone(margin, (h - zoneSize) / 2, zoneSize, zoneSize);
        if (leftZone.contains(pos)) {
            return DropZone::Left;
        }
    }

    // Right zone: right edge (only if on right grid edge)
    if (m_gridCol == m_gridCols - 1) {
        QRect rightZone(w - zoneSize - margin, (h - zoneSize) / 2, zoneSize, zoneSize);
        if (rightZone.contains(pos)) {
            return DropZone::Right;
        }
    }

    // Top zone: top edge (only if on top grid edge)
    if (m_gridRow == 0) {
        QRect topZone((w - zoneSize) / 2, margin, zoneSize, zoneSize);
        if (topZone.contains(pos)) {
            return DropZone::Top;
        }
    }

    // Bottom zone: bottom edge (only if on bottom grid edge)
    if (m_gridRow == m_gridRows - 1) {
        QRect bottomZone((w - zoneSize) / 2, h - zoneSize - margin, zoneSize, zoneSize);
        if (bottomZone.contains(pos)) {
            return DropZone::Bottom;
        }
    }

    // Center zone (replace): center area
    QRect centerZone((w - zoneSize) / 2, (h - zoneSize) / 2, zoneSize, zoneSize);
    if (centerZone.contains(pos)) {
        return DropZone::Replace;
    }

    // Default to replace if not in any specific zone
    return DropZone::Replace;
}

void PlayerCellWidget::updateDropZoneOverlay(const QPoint& pos)
{
    const int w = width();
    const int h = height();
    const int zoneSize = DROP_ZONE_SIZE;
    const int margin = 10;

    // Position the overlay to cover the widget
    m_dropZoneOverlay->setGeometry(rect());

    // Position drop zones and determine visibility
    m_dropZoneReplace->setGeometry((w - zoneSize) / 2, (h - zoneSize) / 2, zoneSize, zoneSize);
    m_dropZoneReplace->show();

    m_dropZoneRight->setGeometry(w - zoneSize - margin, (h - zoneSize) / 2, zoneSize, zoneSize);
    m_dropZoneRight->setVisible(m_gridCol == m_gridCols - 1);

    m_dropZoneBottom->setGeometry((w - zoneSize) / 2, h - zoneSize - margin, zoneSize, zoneSize);
    m_dropZoneBottom->setVisible(m_gridRow == m_gridRows - 1);

    m_dropZoneLeft->setGeometry(margin, (h - zoneSize) / 2, zoneSize, zoneSize);
    m_dropZoneLeft->setVisible(m_gridCol == 0);

    m_dropZoneTop->setGeometry((w - zoneSize) / 2, margin, zoneSize, zoneSize);
    m_dropZoneTop->setVisible(m_gridRow == 0);

    // Highlight the active zone
    DropZone zone = dropZoneAt(pos);
    m_currentDropZone = zone;

    // Reset styles
    QString normalReplace = "background-color: rgba(145, 71, 255, 80); border: 2px dashed rgba(145, 71, 255, 150); border-radius: 8px;";
    QString activeReplace = "background-color: rgba(145, 71, 255, 180); border: 3px solid rgba(145, 71, 255, 255); border-radius: 8px;";
    QString normalRight = "background-color: rgba(0, 150, 255, 80); border: 2px dashed rgba(0, 150, 255, 150); border-radius: 8px;";
    QString activeRight = "background-color: rgba(0, 150, 255, 180); border: 3px solid rgba(0, 150, 255, 255); border-radius: 8px;";
    QString normalBottom = "background-color: rgba(0, 200, 100, 80); border: 2px dashed rgba(0, 200, 100, 150); border-radius: 8px;";
    QString activeBottom = "background-color: rgba(0, 200, 100, 180); border: 3px solid rgba(0, 200, 100, 255); border-radius: 8px;";
    QString normalLeft = "background-color: rgba(255, 150, 0, 80); border: 2px dashed rgba(255, 150, 0, 150); border-radius: 8px;";
    QString activeLeft = "background-color: rgba(255, 150, 0, 180); border: 3px solid rgba(255, 150, 0, 255); border-radius: 8px;";
    QString normalTop = "background-color: rgba(255, 100, 150, 80); border: 2px dashed rgba(255, 100, 150, 150); border-radius: 8px;";
    QString activeTop = "background-color: rgba(255, 100, 150, 180); border: 3px solid rgba(255, 100, 150, 255); border-radius: 8px;";

    m_dropZoneReplace->setStyleSheet(zone == DropZone::Replace ? activeReplace : normalReplace);
    m_dropZoneRight->setStyleSheet(zone == DropZone::Right ? activeRight : normalRight);
    m_dropZoneBottom->setStyleSheet(zone == DropZone::Bottom ? activeBottom : normalBottom);
    m_dropZoneLeft->setStyleSheet(zone == DropZone::Left ? activeLeft : normalLeft);
    m_dropZoneTop->setStyleSheet(zone == DropZone::Top ? activeTop : normalTop);

    m_dropZoneOverlay->show();
    m_dropZoneOverlay->raise();
}

void PlayerCellWidget::hideDropZoneOverlay()
{
    m_dropZoneOverlay->hide();
    m_currentDropZone = DropZone::None;
}
