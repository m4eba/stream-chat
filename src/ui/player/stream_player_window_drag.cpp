#include "stream_player_window.h"
#include "ui/app_menu.h"
#include "player_drag_data.h"
#include "core/logging.h"
#include "player_cell_widget.h"
#include "empty_cell_widget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QApplication>
#include <QScreen>
#include <QMimeData>
#include <QDataStream>
#include <QDrag>
#include <QPushButton>
#include <QLabel>

void StreamPlayerWindow::dragEnterEvent(QDragEnterEvent* event)
{
    qCDebug(lcPlayer) << "[Player] dragEnterEvent, formats:" << event->mimeData()->formats();
    if (acceptPlayerCopy(event)) {
        qCDebug(lcPlayer) << "[Player] Accepting drag with channel data";
        m_showDropOverlay = true;
        update();
    }
}

void StreamPlayerWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (acceptPlayerCopy(event)) {
        auto [row, col] = findDropPosition(event->position().toPoint());

        // Only update if position changed
        if (row != m_dropRow || col != m_dropCol) {
            m_dropRow = row;
            m_dropCol = col;

            // Calculate drop target rect
            if (m_rows > 0 && m_cols > 0) {
                int cellWidth = m_gridWidget->width() / m_cols;
                int cellHeight = m_gridWidget->height() / m_rows;
                m_dropTargetRect = QRect(
                    m_gridWidget->x() + col * cellWidth,
                    m_gridWidget->y() + row * cellHeight,
                    cellWidth, cellHeight
                );
            }
            update();
        }

    }
}

void StreamPlayerWindow::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event)
    m_showDropOverlay = false;
    m_dropTargetRect = QRect();
    update();
}

void StreamPlayerWindow::dropEvent(QDropEvent* event)
{
    qCDebug(lcPlayer) << "[Player] dropEvent received";
    m_showDropOverlay = false;
    m_dropTargetRect = QRect();
    update();

    event->ignore();
    const auto video = PlayedVideo::fromDrag(event->mimeData());
    if (!video || !(event->possibleActions() & Qt::CopyAction)) return;
    const auto [row, col] = findDropPosition(event->position().toPoint());
    m_dropRow = row;
    m_dropCol = col;
    if (showDropMenu(event->position().toPoint(), *video, video->channel.platform(),
                     qobject_cast<QWidget*>(event->source()))) {
        acceptPlayerCopy(event);
    }
}

bool StreamPlayerWindow::showDropMenu(const QPoint& pos, const PlayedVideo& video, PlatformType platform, QWidget* source)
{
    AppMenu menu(this);

    QAction* replaceAction = menu.addAction("Replace current stream");
    QAction* expandRightAction = menu.addAction("Add to the right");
    QAction* expandBottomAction = menu.addAction("Add to the bottom");
    if (source && source == cellAt(m_dropRow, m_dropCol)) replaceAction->setEnabled(false);

    // Disable replace if dropping on empty cell
    if (m_dropRow >= 0 && m_dropRow < m_rows && m_dropCol >= 0 && m_dropCol < m_cols) {
        if (!m_cells[m_dropRow][m_dropCol]) {
            replaceAction->setText("Add here");
        }
    }

    QAction* selected = menu.exec(mapToGlobal(pos));

    if (selected == replaceAction) {
        if (m_dropRow >= 0 && m_dropCol >= 0) {
            if (m_rows == 0 || m_cols == 0) addStream(video, platform);
            else replaceStream(m_dropRow, m_dropCol, video, platform);
            return true;
        }
    } else if (selected == expandRightAction) {
        expandRight(video, platform);
        return true;
    } else if (selected == expandBottomAction) {
        expandBottom(video, platform);
        return true;
    }
    return false;
}

QPair<int, int> StreamPlayerWindow::findDropPosition(const QPoint& pos) const
{
    if (m_rows == 0 || m_cols == 0) {
        return {0, 0};
    }

    int cellWidth = m_gridWidget->width() / m_cols;
    int cellHeight = m_gridWidget->height() / m_rows;

    QPoint localPos = pos - m_gridWidget->pos();
    int col = qBound(0, localPos.x() / cellWidth, m_cols - 1);
    int row = qBound(0, localPos.y() / cellHeight, m_rows - 1);

    return {row, col};
}

void StreamPlayerWindow::tearOff(PlayerCellWidget* cell, const QPoint& globalPos)
{
    int players = 0;
    for (const auto& row : std::as_const(m_cells)) players += row.size() - row.count(nullptr);
    if (players == 1) {  // Already has a window of its own
        if (!isFullScreen()) moveOnScreen(globalPos);
        return;
    }

    const int row = cell->gridRow();
    const int col = cell->gridCol();
    cell->disconnect(this);
    m_cells[row][col] = nullptr;
    StreamPlayerManager::instance()->popOut(cell, globalPos);
    removeCell(row, col);  // Now empty
}

void StreamPlayerWindow::moveOnScreen(const QPoint& globalPos)
{
    const QScreen* target = QApplication::screenAt(globalPos);
    const QRect area = (target ? target : screen())->availableGeometry();
    move(qBound(area.left(), globalPos.x(), qMax(area.left(), area.right() + 1 - width())),
         qBound(area.top(), globalPos.y(), qMax(area.top(), area.bottom() + 1 - height())));
}
