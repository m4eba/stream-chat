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
#include <QPushButton>
#include <QLabel>

void StreamPlayerWindow::startGrid()
{
    m_rows = 1;
    m_cols = 1;
    m_cells = {{nullptr}};
    m_emptyCells = {{nullptr}};
}

void StreamPlayerWindow::addPlayer(PlayerCellWidget* cell)
{
    startGrid();
    cell->setParentWindow(this);
    cell->setEmbeddedMode(false);
    placeCell(cell, 0, 0);
}

void StreamPlayerWindow::addStream(const PlayedVideo& video, PlatformType platform, int row, int col)
{
    // If no position specified, find first available or expand
    if (row < 0 || col < 0) {
        if (m_rows == 0 && m_cols == 0) {
            row = 0;
            col = 0;
            startGrid();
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
                expandRight(video, platform);
                return;
            }
        }
    }

    // Remove empty cell widget if present
    if (row < m_emptyCells.size() && col < m_emptyCells[row].size() && m_emptyCells[row][col]) {
        m_emptyCells[row][col]->deleteLater();
        m_emptyCells[row][col] = nullptr;
    }

    placeCell(new PlayerCellWidget(video, platform, this), row, col);
}

void StreamPlayerWindow::placeCell(PlayerCellWidget* cell, int row, int col)
{
    cell->setGridPosition(row, col, m_rows, m_cols);

    connect(cell, &PlayerCellWidget::closeRequested, this, [this, cell]() {
        removeCell(cell->gridRow(), cell->gridCol());
    });

    connect(cell, &PlayerCellWidget::draggedOut, this, [this, cell]() {
        qCDebug(lcPlayer) << "[Player] Cell dragged out, removing from grid";
        removeCell(cell->gridRow(), cell->gridCol());
    });

    connect(cell, &PlayerCellWidget::droppedOutside, this,
            [this, cell](const QPoint& globalPos) { tearOff(cell, globalPos); });

    m_cells[row][col] = cell;
    m_gridLayout->addWidget(cell, row, col);

    updateLayout();
}

void StreamPlayerWindow::replaceStream(int row, int col, const PlayedVideo& video, PlatformType platform)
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
    addStream(video, platform, row, col);
}

void StreamPlayerWindow::expandRight(const PlayedVideo& video, PlatformType platform)
{
    // Add new column
    m_cols++;
    for (int r = 0; r < m_rows; ++r) {
        m_cells[r].append(nullptr);
        m_emptyCells[r].append(nullptr);
    }

    // Add stream to top-right
    addStream(video, platform, 0, m_cols - 1);
}

void StreamPlayerWindow::expandBottom(const PlayedVideo& video, PlatformType platform)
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
    addStream(video, platform, m_rows - 1, 0);
}

void StreamPlayerWindow::expandLeft(const PlayedVideo& video, PlatformType platform)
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
    addStream(video, platform, 0, 0);
    updateLayout();
}

void StreamPlayerWindow::expandTop(const PlayedVideo& video, PlatformType platform)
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
    addStream(video, platform, 0, 0);
    updateLayout();
}

void StreamPlayerWindow::insertStreamAt(int row, int col, const PlayedVideo& video, PlatformType platform)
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
        replaceStream(row, col, video, platform);
    } else {
        addStream(video, platform, row, col);
    }
}

void StreamPlayerWindow::fillEmptyCell(int row, int col, const PlayedVideo& video, PlatformType platform)
{
    if (row < 0 || row >= m_rows || col < 0 || col >= m_cols) {
        return;
    }

    // Only fill if the cell is actually empty
    if (!m_cells[row][col]) {
        addStream(video, platform, row, col);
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
    if (!isFullScreen()) resize(width(), qMax(newHeight, m_rows * MIN_CELL_SIZE));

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
    if (!isFullScreen()) resize(qMax(newWidth, m_cols * MIN_CELL_SIZE), height());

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
