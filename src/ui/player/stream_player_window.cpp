#include "stream_player_window.h"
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
#include <QMenu>
#include <QPushButton>
#include <QLabel>

// StreamPlayerManager implementation
StreamPlayerManager* StreamPlayerManager::s_instance = nullptr;

StreamPlayerManager* StreamPlayerManager::instance()
{
    if (!s_instance) {
        s_instance = new StreamPlayerManager();
    }
    return s_instance;
}

StreamPlayerManager::StreamPlayerManager(QObject* parent)
    : QObject(parent)
{
}

void StreamPlayerManager::openPlayer(const Channel& channel, PlatformType platform)
{
    qCDebug(lcPlayer) << "[Player] StreamPlayerManager::openPlayer called for:" << channel.name() << "platform:" << static_cast<int>(platform);
    StreamPlayerWindow* window = new StreamPlayerWindow();
    qCDebug(lcPlayer) << "[Player] StreamPlayerWindow created";
    window->addStream(channel, platform);
    qCDebug(lcPlayer) << "[Player] Stream added to window";
    m_windows.append(window);

    connect(window, &QObject::destroyed, this, [this, window]() {
        removeWindow(window);
    });

    emit windowOpened(window);
    qCDebug(lcPlayer) << "[Player] About to show window, geometry:" << window->geometry();
    window->show();
    window->raise();
    window->activateWindow();
    qCDebug(lcPlayer) << "[Player] Window shown and raised";
}

void StreamPlayerManager::removeWindow(StreamPlayerWindow* window)
{
    m_windows.removeAll(window);
    emit windowClosed(window);
}

void StreamPlayerManager::closeAllWindows()
{
    // Create a copy of the list because closing windows will modify m_windows
    QList<StreamPlayerWindow*> windows = m_windows;
    for (StreamPlayerWindow* window : windows) {
        if (window) {
            window->close();
        }
    }
}

void StreamPlayerManager::muteAllExcept(PlayerCellWidget* cell)
{
    for (PlayerCellWidget* c : m_autoMuteCells) {
        if (c != cell) {
            c->setMuted(true);
        }
    }
}

void StreamPlayerManager::registerAutoMuteCell(PlayerCellWidget* cell)
{
    if (!m_autoMuteCells.contains(cell)) {
        m_autoMuteCells.append(cell);
    }
}

void StreamPlayerManager::unregisterAutoMuteCell(PlayerCellWidget* cell)
{
    m_autoMuteCells.removeAll(cell);
}

// StreamPlayerWindow implementation
const int StreamPlayerWindow::RESIZE_MARGIN;
const int StreamPlayerWindow::MIN_CELL_SIZE;

StreamPlayerWindow::StreamPlayerWindow(QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setAcceptDrops(true);
    setMouseTracking(true);

    setupUi();

    // Default size
    resize(640, 360);

    // Position in center of the screen that contains the cursor
    QScreen* screen = QApplication::screenAt(QCursor::pos());
    if (!screen) {
        screen = QApplication::primaryScreen();
    }
    if (screen) {
        QRect screenRect = screen->availableGeometry();
        // Center on screen
        int x = screenRect.x() + (screenRect.width() - width()) / 2;
        int y = screenRect.y() + (screenRect.height() - height()) / 2;
        move(x, y);
        qCDebug(lcPlayer) << "[Player] Window centered at:" << x << y << "on screen:" << screenRect;
    }
}

StreamPlayerWindow::~StreamPlayerWindow()
{
}

void StreamPlayerWindow::setupUi()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(0);

    m_gridWidget = new QWidget();
    m_gridWidget->setObjectName("gridWidget");
    m_gridWidget->setStyleSheet("#gridWidget { background: #18181b; border-radius: 8px; }");

    m_gridWidget->setCursor(Qt::ArrowCursor);

    m_gridLayout = new QGridLayout(m_gridWidget);
    m_gridLayout->setContentsMargins(2, 2, 2, 2);
    m_gridLayout->setSpacing(2);

    mainLayout->addWidget(m_gridWidget);
}

void StreamPlayerWindow::addStream(const Channel& channel, PlatformType platform, int row, int col)
{
    // If no position specified, find first available or expand
    if (row < 0 || col < 0) {
        if (m_rows == 0 && m_cols == 0) {
            row = 0;
            col = 0;
            m_rows = 1;
            m_cols = 1;
            m_cells.append(QList<PlayerCellWidget*>());
            m_cells[0].append(nullptr);
            m_emptyCells.append(QList<EmptyCellWidget*>());
            m_emptyCells[0].append(nullptr);
        } else {
            // Find first empty cell
            bool found = false;
            for (int r = 0; r < m_rows && !found; ++r) {
                for (int c = 0; c < m_cols && !found; ++c) {
                    if (!m_cells[r][c]) {
                        row = r;
                        col = c;
                        found = true;
                    }
                }
            }
            if (!found) {
                // Expand to the right
                expandRight(channel, platform);
                return;
            }
        }
    }

    // Remove empty cell widget if present
    if (row < m_emptyCells.size() && col < m_emptyCells[row].size() && m_emptyCells[row][col]) {
        m_emptyCells[row][col]->deleteLater();
        m_emptyCells[row][col] = nullptr;
    }

    // Create cell
    PlayerCellWidget* cell = new PlayerCellWidget(channel, platform, this);
    cell->setGridPosition(row, col, m_rows, m_cols);

    connect(cell, &PlayerCellWidget::closeRequested, this, [this, cell]() {
        removeCell(cell->gridRow(), cell->gridCol());
    });

    connect(cell, &PlayerCellWidget::draggedOut, this, [this, cell]() {
        qCDebug(lcPlayer) << "[Player] Cell dragged out, removing from grid";
        removeCell(cell->gridRow(), cell->gridCol());
    });

    m_cells[row][col] = cell;
    m_gridLayout->addWidget(cell, row, col);

    updateLayout();
}

void StreamPlayerWindow::replaceStream(int row, int col, const Channel& channel, PlatformType platform)
{
    if (row < 0 || row >= m_rows || col < 0 || col >= m_cols) {
        return;
    }

    // Remove existing cell
    if (m_cells[row][col]) {
        m_cells[row][col]->deleteLater();
        m_cells[row][col] = nullptr;
    }

    // Add new stream
    addStream(channel, platform, row, col);
}

void StreamPlayerWindow::expandRight(const Channel& channel, PlatformType platform)
{
    // Add new column
    m_cols++;
    for (int r = 0; r < m_rows; ++r) {
        m_cells[r].append(nullptr);
        m_emptyCells[r].append(nullptr);
    }

    // Add stream to top-right
    addStream(channel, platform, 0, m_cols - 1);
}

void StreamPlayerWindow::expandBottom(const Channel& channel, PlatformType platform)
{
    // Add new row
    m_rows++;
    m_cells.append(QList<PlayerCellWidget*>());
    m_emptyCells.append(QList<EmptyCellWidget*>());
    for (int c = 0; c < m_cols; ++c) {
        m_cells[m_rows - 1].append(nullptr);
        m_emptyCells[m_rows - 1].append(nullptr);
    }

    // Add stream to bottom-left
    addStream(channel, platform, m_rows - 1, 0);
}

void StreamPlayerWindow::expandLeft(const Channel& channel, PlatformType platform)
{
    // Insert new column at position 0
    m_cols++;

    // Shift all cells right and update their grid positions
    for (int r = 0; r < m_rows; ++r) {
        m_cells[r].prepend(nullptr);
        m_emptyCells[r].prepend(nullptr);
        // Update grid positions for all cells in this row
        for (int c = 1; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->setGridPosition(r, c);
            }
            if (m_emptyCells[r][c]) {
                m_emptyCells[r][c]->setGridPosition(r, c);
            }
        }
    }

    // Add stream to top-left
    addStream(channel, platform, 0, 0);
    updateLayout();
}

void StreamPlayerWindow::expandTop(const Channel& channel, PlatformType platform)
{
    // Insert new row at position 0
    m_rows++;

    // Prepend empty row
    m_cells.prepend(QList<PlayerCellWidget*>());
    m_emptyCells.prepend(QList<EmptyCellWidget*>());
    for (int c = 0; c < m_cols; ++c) {
        m_cells[0].append(nullptr);
        m_emptyCells[0].append(nullptr);
    }

    // Update grid positions for all existing cells (now shifted down)
    for (int r = 1; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->setGridPosition(r, c);
            }
            if (m_emptyCells[r][c]) {
                m_emptyCells[r][c]->setGridPosition(r, c);
            }
        }
    }

    // Add stream to top-left
    addStream(channel, platform, 0, 0);
    updateLayout();
}

void StreamPlayerWindow::insertStreamAt(int row, int col, const Channel& channel, PlatformType platform)
{
    // Ensure grid is big enough
    while (m_rows <= row) {
        m_rows++;
        m_cells.append(QList<PlayerCellWidget*>());
        m_emptyCells.append(QList<EmptyCellWidget*>());
        for (int c = 0; c < m_cols; ++c) {
            m_cells[m_rows - 1].append(nullptr);
            m_emptyCells[m_rows - 1].append(nullptr);
        }
    }
    while (m_cols <= col) {
        m_cols++;
        for (int r = 0; r < m_rows; ++r) {
            m_cells[r].append(nullptr);
            m_emptyCells[r].append(nullptr);
        }
    }

    // If cell is occupied, shift or replace
    if (m_cells[row][col]) {
        // Replace
        replaceStream(row, col, channel, platform);
    } else {
        addStream(channel, platform, row, col);
    }
}

void StreamPlayerWindow::fillEmptyCell(int row, int col, const Channel& channel, PlatformType platform)
{
    if (row < 0 || row >= m_rows || col < 0 || col >= m_cols) {
        return;
    }

    // Only fill if the cell is actually empty
    if (!m_cells[row][col]) {
        addStream(channel, platform, row, col);
    }
}

void StreamPlayerWindow::removeCell(int row, int col)
{
    if (row < 0 || row >= m_rows || col < 0 || col >= m_cols) {
        return;
    }

    if (m_cells[row][col]) {
        m_cells[row][col]->deleteLater();
        m_cells[row][col] = nullptr;
    }

    // Also remove empty cell widget if present
    if (m_emptyCells[row][col]) {
        m_emptyCells[row][col]->deleteLater();
        m_emptyCells[row][col] = nullptr;
    }

    // Check if this was the last cell
    bool hasAnyCells = false;
    for (int r = 0; r < m_rows && !hasAnyCells; ++r) {
        for (int c = 0; c < m_cols && !hasAnyCells; ++c) {
            if (m_cells[r][c]) {
                hasAnyCells = true;
            }
        }
    }

    if (!hasAnyCells) {
        close();
        return;
    }

    // Auto-remove empty rows and columns
    // Check and remove the row if it's now empty (and we have more than 1 row)
    if (m_rows > 1 && isRowEmpty(row)) {
        removeRow(row);
        // removeRow calls updateLayout, so we're done
        return;
    }

    // Check and remove the column if it's now empty (and we have more than 1 column)
    if (m_cols > 1 && isColumnEmpty(col)) {
        removeColumn(col);
        // removeColumn calls updateLayout, so we're done
        return;
    }

    // updateLayout will create empty cell widget automatically
    updateRemoveRowColumnButtons();
    updateLayout();
}

bool StreamPlayerWindow::isRowEmpty(int row) const
{
    if (row < 0 || row >= m_rows) return true;
    for (int c = 0; c < m_cols; ++c) {
        if (m_cells[row][c]) return false;
    }
    return true;
}

bool StreamPlayerWindow::isColumnEmpty(int col) const
{
    if (col < 0 || col >= m_cols) return true;
    for (int r = 0; r < m_rows; ++r) {
        if (m_cells[r][col]) return false;
    }
    return true;
}

void StreamPlayerWindow::removeRow(int row)
{
    if (row < 0 || row >= m_rows || m_rows <= 1) return;

    // Calculate new height (shrink proportionally)
    int oldRows = m_rows;
    int newHeight = height() * (oldRows - 1) / oldRows;

    // Remove all cells in the row
    for (int c = 0; c < m_cols; ++c) {
        if (m_cells[row][c]) {
            m_cells[row][c]->deleteLater();
        }
        if (m_emptyCells[row][c]) {
            m_emptyCells[row][c]->deleteLater();
        }
    }

    m_cells.removeAt(row);
    m_emptyCells.removeAt(row);
    m_rows--;

    // Update grid positions
    for (int r = row; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->setGridPosition(r, c);
            }
            if (m_emptyCells[r][c]) {
                m_emptyCells[r][c]->setGridPosition(r, c);
            }
        }
    }

    // Shrink window height
    resize(width(), qMax(newHeight, m_rows * MIN_CELL_SIZE));

    updateLayout();
}

void StreamPlayerWindow::removeColumn(int col)
{
    if (col < 0 || col >= m_cols || m_cols <= 1) return;

    // Calculate new width (shrink proportionally)
    int oldCols = m_cols;
    int newWidth = width() * (oldCols - 1) / oldCols;

    // Remove all cells in the column
    for (int r = 0; r < m_rows; ++r) {
        if (m_cells[r][col]) {
            m_cells[r][col]->deleteLater();
        }
        if (m_emptyCells[r][col]) {
            m_emptyCells[r][col]->deleteLater();
        }
        m_cells[r].removeAt(col);
        m_emptyCells[r].removeAt(col);
    }

    m_cols--;

    // Update grid positions
    for (int r = 0; r < m_rows; ++r) {
        for (int c = col; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->setGridPosition(r, c);
            }
            if (m_emptyCells[r][c]) {
                m_emptyCells[r][c]->setGridPosition(r, c);
            }
        }
    }

    // Shrink window width
    resize(qMax(newWidth, m_cols * MIN_CELL_SIZE), height());

    updateLayout();
}

PlayerCellWidget* StreamPlayerWindow::cellAt(int row, int col) const
{
    if (row < 0 || row >= m_rows || col < 0 || col >= m_cols) {
        return nullptr;
    }
    return m_cells[row][col];
}

void StreamPlayerWindow::updateLayout()
{
    // Clear and rebuild grid layout
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        // Don't delete the widgets, just remove from layout
    }

    // Reset all stretch factors first (QGridLayout keeps old ones)
    for (int r = 0; r < m_gridLayout->rowCount(); ++r) {
        m_gridLayout->setRowStretch(r, 0);
        m_gridLayout->setRowMinimumHeight(r, 0);
    }
    for (int c = 0; c < m_gridLayout->columnCount(); ++c) {
        m_gridLayout->setColumnStretch(c, 0);
        m_gridLayout->setColumnMinimumWidth(c, 0);
    }

    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->setGridPosition(r, c, m_rows, m_cols);
                m_gridLayout->addWidget(m_cells[r][c], r, c);
            } else {
                // Create empty cell widget on demand if it doesn't exist
                if (!m_emptyCells[r][c]) {
                    m_emptyCells[r][c] = new EmptyCellWidget(this, r, c, m_gridWidget);
                }
                m_emptyCells[r][c]->setGridPosition(r, c);
                m_gridLayout->addWidget(m_emptyCells[r][c], r, c);
            }
        }
    }

    // Set uniform stretch for active rows/columns only
    for (int r = 0; r < m_rows; ++r) {
        m_gridLayout->setRowStretch(r, 1);
    }
    for (int c = 0; c < m_cols; ++c) {
        m_gridLayout->setColumnStretch(c, 1);
    }

    // Update remove row/column buttons for empty rows/columns
    updateRemoveRowColumnButtons();
}

void StreamPlayerWindow::updateRemoveRowColumnButtons()
{
    // Clear existing buttons
    for (QPushButton* btn : m_removeRowButtons) {
        m_gridLayout->removeWidget(btn);
        btn->deleteLater();
    }
    m_removeRowButtons.clear();

    for (QPushButton* btn : m_removeColButtons) {
        m_gridLayout->removeWidget(btn);
        btn->deleteLater();
    }
    m_removeColButtons.clear();

    // Only show remove buttons if we have more than 1 row/col
    if (m_rows <= 1 && m_cols <= 1) {
        return;
    }

    // Check each row for emptiness and add remove button if empty
    for (int r = 0; r < m_rows; ++r) {
        if (isRowEmpty(r) && m_rows > 1) {
            QPushButton* btn = new QPushButton(QString::fromUtf8("\u2716 Remove Row"), m_gridWidget);
            btn->setStyleSheet(
                "QPushButton { background: rgba(255,100,100,0.8); color: white; border: none; "
                "border-radius: 4px; padding: 8px 16px; font-size: 12px; }"
                "QPushButton:hover { background: rgba(255,50,50,0.9); }"
            );
            btn->setCursor(Qt::PointingHandCursor);
            connect(btn, &QPushButton::clicked, this, [this, r]() {
                removeRow(r);
            });
            // Place button spanning all columns in this row
            m_gridLayout->addWidget(btn, r, 0, 1, m_cols, Qt::AlignCenter);
            m_removeRowButtons.append(btn);
        }
    }

    // Check each column for emptiness and add remove button if empty
    for (int c = 0; c < m_cols; ++c) {
        if (isColumnEmpty(c) && m_cols > 1) {
            QPushButton* btn = new QPushButton(QString::fromUtf8("\u2716 Remove Column"), m_gridWidget);
            btn->setStyleSheet(
                "QPushButton { background: rgba(255,100,100,0.8); color: white; border: none; "
                "border-radius: 4px; padding: 8px 16px; font-size: 12px; }"
                "QPushButton:hover { background: rgba(255,50,50,0.9); }"
            );
            btn->setCursor(Qt::PointingHandCursor);
            connect(btn, &QPushButton::clicked, this, [this, c]() {
                removeColumn(c);
            });
            // Place button spanning all rows in this column
            m_gridLayout->addWidget(btn, 0, c, m_rows, 1, Qt::AlignCenter);
            m_removeColButtons.append(btn);
        }
    }
}

void StreamPlayerWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->globalPosition().toPoint();

        // Check for resize edges
        QRect r = rect();
        m_resizeEdge = 0;

        if (event->position().x() < RESIZE_MARGIN) m_resizeEdge |= 1; // Left
        if (event->position().x() > r.width() - RESIZE_MARGIN) m_resizeEdge |= 2; // Right
        if (event->position().y() < RESIZE_MARGIN) m_resizeEdge |= 4; // Top
        if (event->position().y() > r.height() - RESIZE_MARGIN) m_resizeEdge |= 8; // Bottom

        if (m_resizeEdge) {
            m_isResizing = true;
            m_resizeStartPos = event->globalPosition().toPoint();
            m_resizeStartWindowPos = pos();
            m_resizeStartSize = size();
        } else {
            m_isDragging = true;
        }
    }
    QWidget::mousePressEvent(event);
}

void StreamPlayerWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (m_isResizing) {
        QPoint delta = event->globalPosition().toPoint() - m_resizeStartPos;
        QSize newSize = m_resizeStartSize;
        QPoint newPos = m_resizeStartWindowPos;

        if (m_resizeEdge & 2) { // Right
            newSize.setWidth(m_resizeStartSize.width() + delta.x());
        }
        if (m_resizeEdge & 1) { // Left
            int newWidth = m_resizeStartSize.width() - delta.x();
            if (newWidth >= m_cols * MIN_CELL_SIZE) {
                newSize.setWidth(newWidth);
                newPos.setX(m_resizeStartWindowPos.x() + delta.x());
            }
        }
        if (m_resizeEdge & 8) { // Bottom
            newSize.setHeight(m_resizeStartSize.height() + delta.y());
        }
        if (m_resizeEdge & 4) { // Top
            int newHeight = m_resizeStartSize.height() - delta.y();
            if (newHeight >= m_rows * MIN_CELL_SIZE) {
                newSize.setHeight(newHeight);
                newPos.setY(m_resizeStartWindowPos.y() + delta.y());
            }
        }

        // Apply minimum size
        int minWidth = m_cols * MIN_CELL_SIZE;
        int minHeight = m_rows * MIN_CELL_SIZE;
        if (newSize.width() < minWidth) newSize.setWidth(minWidth);
        if (newSize.height() < minHeight) newSize.setHeight(minHeight);

        if (newSize != size() || newPos != pos()) {
            setGeometry(QRect(newPos, newSize));
        }
    } else if (m_isDragging) {
        QPoint delta = event->globalPosition().toPoint() - m_dragStartPos;
        move(pos() + delta);
        m_dragStartPos = event->globalPosition().toPoint();
    } else {
        // Update cursor based on edge
        QRect r = rect();
        int edge = 0;
        if (event->position().x() < RESIZE_MARGIN) edge |= 1;
        if (event->position().x() > r.width() - RESIZE_MARGIN) edge |= 2;
        if (event->position().y() < RESIZE_MARGIN) edge |= 4;
        if (event->position().y() > r.height() - RESIZE_MARGIN) edge |= 8;

        if (edge == 1 || edge == 2) setCursor(Qt::SizeHorCursor);
        else if (edge == 4 || edge == 8) setCursor(Qt::SizeVerCursor);
        else if (edge == 5 || edge == 10) setCursor(Qt::SizeFDiagCursor);
        else if (edge == 6 || edge == 9) setCursor(Qt::SizeBDiagCursor);
        else setCursor(Qt::ArrowCursor);
    }
    QWidget::mouseMoveEvent(event);
}

void StreamPlayerWindow::mouseReleaseEvent(QMouseEvent* event)
{
    m_isDragging = false;
    m_isResizing = false;
    m_resizeEdge = 0;
    QWidget::mouseReleaseEvent(event);
}

void StreamPlayerWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
}

void StreamPlayerWindow::closeEvent(QCloseEvent* event)
{
    // Stop all streams
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (m_cells[r][c]) {
                m_cells[r][c]->stop();
            }
        }
    }
    QWidget::closeEvent(event);
}

void StreamPlayerWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw rounded background
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(24, 24, 27));
    painter.drawRoundedRect(rect(), 8, 8);

    // Draw drop overlay if active
    if (m_showDropOverlay && m_dropTargetRect.isValid()) {
        painter.setBrush(QColor(145, 71, 255, 100)); // Purple overlay
        painter.drawRoundedRect(m_dropTargetRect, 4, 4);
    }
}

void StreamPlayerWindow::dragEnterEvent(QDragEnterEvent* event)
{
    qCDebug(lcPlayer) << "[Player] dragEnterEvent, formats:" << event->mimeData()->formats();
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        qCDebug(lcPlayer) << "[Player] Accepting drag with channel data";
        event->acceptProposedAction();
        m_showDropOverlay = true;
        update();
    }
}

void StreamPlayerWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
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

        event->acceptProposedAction();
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

    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);

        int tabIndex; // Skip tab index
        QString channelName, displayName;
        int platformInt;
        stream >> tabIndex >> channelName >> displayName >> platformInt;

        qCDebug(lcPlayer) << "[Player] Drop received - channel:" << channelName << "display:" << displayName << "platform:" << platformInt;

        PlatformType platform = static_cast<PlatformType>(platformInt);
        Channel channel(channelName, channelName, displayName, platform);

        // Show drop menu with options
        showDropMenu(event->position().toPoint(), channel, platform);
        event->acceptProposedAction();
    } else {
        qCDebug(lcPlayer) << "[Player] Drop event did not have channel data, formats:" << event->mimeData()->formats();
    }
}

void StreamPlayerWindow::showDropMenu(const QPoint& pos, const Channel& channel, PlatformType platform)
{
    QMenu menu(this);

    QAction* replaceAction = menu.addAction("Replace current stream");
    QAction* expandRightAction = menu.addAction("Add to the right");
    QAction* expandBottomAction = menu.addAction("Add to the bottom");

    // Disable replace if dropping on empty cell
    if (m_dropRow >= 0 && m_dropRow < m_rows && m_dropCol >= 0 && m_dropCol < m_cols) {
        if (!m_cells[m_dropRow][m_dropCol]) {
            replaceAction->setText("Add here");
        }
    }

    QAction* selected = menu.exec(mapToGlobal(pos));

    if (selected == replaceAction) {
        if (m_dropRow >= 0 && m_dropCol >= 0) {
            replaceStream(m_dropRow, m_dropCol, channel, platform);
        }
    } else if (selected == expandRightAction) {
        expandRight(channel, platform);
    } else if (selected == expandBottomAction) {
        expandBottom(channel, platform);
    }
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
