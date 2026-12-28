#include "stream_player_window.h"
#include "core/logging.h"
#include "player_cell_widget.h"
#include "empty_cell_widget.h"
#include "vod/vod_session.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QApplication>
#include <QScreen>
#include <QWindow>
#include <QMimeData>
#include <QDataStream>
#include <QDrag>
#include <QPushButton>
#include <QLabel>
#include <algorithm>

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

void StreamPlayerManager::openVod(const Vod& vod, double seconds)
{
    const auto session = VodSession::get(vod.platform, vod.id);
    session->setVod(vod);
    session->seek(seconds);
    openPlayer({Channel(vod.channelId, vod.channelName, vod.displayName, vod.platform), vod.id}, vod.platform);
    emit vodOpened(vod);
}

// A second player of the same VOD would be out of step with the chat replay
static bool showPlayerOfVod(PlatformType platform, const QString& vodId)
{
    if (vodId.isEmpty()) return false;
    auto* cell = qobject_cast<PlayerCellWidget*>(VodSession::get(platform, vodId)->player());
    if (!cell) return false;
    if (!cell->isPlaying()) cell->play();
    cell->window()->raise();
    cell->window()->activateWindow();
    return true;
}

void StreamPlayerManager::openPlayer(const PlayedVideo& video, PlatformType platform)
{
    if (showPlayerOfVod(platform, video.vodId)) return;
    qCDebug(lcPlayer) << "[Player] StreamPlayerManager::openPlayer called for:" << video.channel.name() << "platform:" << static_cast<int>(platform);
    StreamPlayerWindow* window = new StreamPlayerWindow();
    qCDebug(lcPlayer) << "[Player] StreamPlayerWindow created";
    window->addStream(video, platform);
    qCDebug(lcPlayer) << "[Player] Stream added to window";
    showWindow(window);
}

void StreamPlayerManager::popOut(PlayerCellWidget* cell, const QPoint& globalPos)
{
    auto* window = new StreamPlayerWindow();
    window->addPlayer(cell);
    if (!globalPos.isNull()) window->moveOnScreen(globalPos);
    showWindow(window);
}

void StreamPlayerManager::showWindow(StreamPlayerWindow* window)
{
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

bool StreamPlayerManager::hasOtherUnmutedCell(PlayerCellWidget* cell) const
{
    return std::any_of(m_autoMuteCells.begin(), m_autoMuteCells.end(),
                       [cell](PlayerCellWidget* c) { return c != cell && c->hasSound(); });
}

bool StreamPlayerManager::isLinked(const Channel& channel) const
{
    return m_linkedChannels.contains({channel.platform(), channel.id()});
}

void StreamPlayerManager::setLinked(const Channel& channel, bool linked)
{
    const ChannelKey key(channel.platform(), channel.id());
    if (linked) {
        m_linkedChannels.insert(key);
    } else {
        m_linkedChannels.remove(key);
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
    new FullScreen(this, this);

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
    mainLayout->setContentsMargins(WINDOW_MARGIN, WINDOW_MARGIN, WINDOW_MARGIN, WINDOW_MARGIN);
    mainLayout->setSpacing(0);

    m_gridWidget = new QWidget();
    m_gridWidget->setObjectName("gridWidget");
    m_gridWidget->setStyleSheet("#gridWidget { background: #18181b; border-radius: 8px; }");

    m_gridWidget->setCursor(Qt::ArrowCursor);

    m_gridLayout = new QGridLayout(m_gridWidget);
    m_gridLayout->setContentsMargins(GRID_MARGIN, GRID_MARGIN, GRID_MARGIN, GRID_MARGIN);
    m_gridLayout->setSpacing(2);

    mainLayout->addWidget(m_gridWidget);
}

void StreamPlayerWindow::setFullScreen(bool isFullScreen)
{
    const int windowMargin = isFullScreen ? 0 : WINDOW_MARGIN;
    const int gridMargin = isFullScreen ? 0 : GRID_MARGIN;
    layout()->setContentsMargins(windowMargin, windowMargin, windowMargin, windowMargin);
    m_gridLayout->setContentsMargins(gridMargin, gridMargin, gridMargin, gridMargin);
    m_isDragging = m_isResizing = false;
    for (auto* cell : findChildren<PlayerCellWidget*>()) {
        // The mouse doesn't always enter it again
        if (!isFullScreen && cell->underMouse()) cell->showControls();
        else cell->hideControls();
    }
}

void StreamPlayerWindow::showControlsAt(const QPoint& globalPos)
{
    for (auto* cell : findChildren<PlayerCellWidget*>()) {
        const bool isAtMouse = cell->rect().contains(cell->mapFromGlobal(globalPos));
        if (isAtMouse == cell->areControlsVisible()) continue;
        if (isAtMouse) cell->showControls();
        else cell->hideControls();
    }
}

void StreamPlayerWindow::hideControls()
{
    for (auto* cell : findChildren<PlayerCellWidget*>()) cell->hideControls();
}

bool StreamPlayerWindow::keepsControlsAt(const QPoint& globalPos) const
{
    const auto cells = findChildren<PlayerCellWidget*>();
    return std::any_of(cells.begin(), cells.end(), [&](auto* cell) { return cell->hasControlsAt(globalPos); });
}

bool StreamPlayerWindow::event(QEvent* event)
{
    // A dialog blocks this window, so if it were on top of the dialog, it couldn't be moved away.
    // The flag of the widget would close and open the window
    if (event->type() == QEvent::WindowBlocked) windowHandle()->setFlag(Qt::WindowStaysOnTopHint, false);
    if (event->type() == QEvent::WindowUnblocked) windowHandle()->setFlag(Qt::WindowStaysOnTopHint, true);
    return QWidget::event(event);
}

void StreamPlayerWindow::mousePressEvent(QMouseEvent* event)
{
    // In full screen it can't be moved or resized
    if (event->button() == Qt::LeftButton && !isFullScreen()) {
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
    } else if (!isFullScreen()) {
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
