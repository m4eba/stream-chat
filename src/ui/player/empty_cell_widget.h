#ifndef EMPTY_CELL_WIDGET_H
#define EMPTY_CELL_WIDGET_H

#include <QWidget>
#include <QLabel>
#include "core/models/channel.h"
#include "core/models/platform_type.h"

class StreamPlayerWindow;

class EmptyCellWidget : public QWidget {
    Q_OBJECT

public:
    explicit EmptyCellWidget(StreamPlayerWindow* parentWindow, int row, int col, QWidget* parent = nullptr);

    int gridRow() const { return m_gridRow; }
    int gridCol() const { return m_gridCol; }
    void setGridPosition(int row, int col, int totalRows = -1, int totalCols = -1);

protected:
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    StreamPlayerWindow* m_parentWindow;
    int m_gridRow;
    int m_gridCol;

    QWidget* m_dropZoneOverlay = nullptr;
    QWidget* m_dropZoneReplace = nullptr;
    bool m_showDropOverlay = false;

    static const int DROP_ZONE_SIZE = 80;
};

#endif // EMPTY_CELL_WIDGET_H
