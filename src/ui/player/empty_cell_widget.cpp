#include "empty_cell_widget.h"
#include "stream_player_window.h"
#include <QPainter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDataStream>
#include <QVBoxLayout>
#include <QLabel>

EmptyCellWidget::EmptyCellWidget(StreamPlayerWindow* parentWindow, int row, int col, QWidget* parent)
    : QWidget(parent)
    , m_parentWindow(parentWindow)
    , m_gridRow(row)
    , m_gridCol(col)
{
    setMinimumSize(160, 90);
    setAcceptDrops(true);

    // Create drop zone overlay (hidden by default)
    m_dropZoneOverlay = new QWidget(this);
    m_dropZoneOverlay->setObjectName("dropZoneOverlay");
    m_dropZoneOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropZoneOverlay->hide();
    m_dropZoneOverlay->setStyleSheet("background-color: rgba(0, 0, 0, 100);");

    // Create replace zone
    m_dropZoneReplace = new QWidget(m_dropZoneOverlay);
    m_dropZoneReplace->setAttribute(Qt::WA_TransparentForMouseEvents);
    QVBoxLayout* layout = new QVBoxLayout(m_dropZoneReplace);
    layout->setContentsMargins(4, 4, 4, 4);
    QLabel* label = new QLabel("Drop Here");
    label->setAlignment(Qt::AlignCenter);
    label->setStyleSheet("color: white; font-weight: bold; font-size: 12px; background: transparent; border: none;");
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(label);
}

void EmptyCellWidget::setGridPosition(int row, int col, int totalRows, int totalCols)
{
    Q_UNUSED(totalRows)
    Q_UNUSED(totalCols)
    m_gridRow = row;
    m_gridCol = col;
}

void EmptyCellWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
}

void EmptyCellWidget::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();

        // Position and show overlay
        m_dropZoneOverlay->setGeometry(rect());

        const int w = width();
        const int h = height();
        m_dropZoneReplace->setGeometry((w - DROP_ZONE_SIZE) / 2, (h - DROP_ZONE_SIZE) / 2, DROP_ZONE_SIZE, DROP_ZONE_SIZE);
        m_dropZoneReplace->setStyleSheet("background-color: rgba(145, 71, 255, 180); border: 3px solid rgba(145, 71, 255, 255); border-radius: 8px;");

        m_dropZoneOverlay->show();
        m_dropZoneOverlay->raise();
        m_showDropOverlay = true;
    }
}

void EmptyCellWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();
    }
}

void EmptyCellWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event)
    m_dropZoneOverlay->hide();
    m_showDropOverlay = false;
}

void EmptyCellWidget::dropEvent(QDropEvent* event)
{
    m_dropZoneOverlay->hide();
    m_showDropOverlay = false;

    if (!m_parentWindow || !event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        return;
    }

    QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
    QDataStream stream(&data, QIODevice::ReadOnly);
    int tabIndex; // Skip tab index
    QString channelName, displayName;
    int platformInt;
    stream >> tabIndex >> channelName >> displayName >> platformInt;

    PlatformType platform = static_cast<PlatformType>(platformInt);
    Channel channel(channelName, channelName, displayName, platform);

    // Fill this empty cell with the stream
    m_parentWindow->fillEmptyCell(m_gridRow, m_gridCol, channel, platform);

    event->acceptProposedAction();
}
