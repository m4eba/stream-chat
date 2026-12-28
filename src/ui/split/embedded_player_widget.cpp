#include "embedded_player_widget.h"
#include "ui/player/player_cell_widget.h"
#include "ui/player/stream_player_window.h"
#include "core/models/channel.h"
#include "view_drag.h"
#include "vod/vod_views.h"
#include <QVBoxLayout>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QIcon>
#include <QPainter>
#include <QPushButton>

EmbeddedPlayerWidget::EmbeddedPlayerWidget(const ViewKey& view,
                                             const QString& channelName,
                                             QWidget* parent)
    : PaneView(parent)
    , m_key(view.channel)
    , m_channelName(channelName)
{
    // Accept drops so we can show drop zones and forward to SplitPane
    setAcceptDrops(true);

    // Create channel from connection key
    Channel channel(m_key.channelId, channelName, channelName, m_key.platform);

    // Create player without a parent window (embedded mode)
    m_player = new PlayerCellWidget({channel, VodViews::vodId(view)}, m_key.platform, nullptr, this);
    m_player->setEmbeddedMode(true);  // This disables acceptDrops on player

    // Layout
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_player);

    // Create drop zone overlay (sits on top of OpenGL video widget)
    m_dropZoneOverlay = new QWidget(this);
    m_dropZoneOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropZoneOverlay->setStyleSheet("background: transparent;");
    m_dropZoneOverlay->hide();

    // Forward close signal
    connect(m_player, &PlayerCellWidget::closeRequested,
            this, &EmbeddedPlayerWidget::closeRequested);
    // By the channel name in the video, like the pane by its header
    connect(m_player, &PlayerCellWidget::droppedOutside, this, [this](const QPoint& globalPos) {
        moveToOwnWindow(globalPos);
        emit closeRequested();
    });
}

EmbeddedPlayerWidget::~EmbeddedPlayerWidget()
{
}

void EmbeddedPlayerWidget::showControls(bool isShown, int top)
{
    m_player->setControlsTop(top);
    if (isShown) m_player->showControls();
    else m_player->hideControls();
}

bool EmbeddedPlayerWidget::hasControlsAt(const QPoint& globalPos) const
{
    return m_player->hasControlsAt(globalPos);
}

QList<QWidget*> EmbeddedPlayerWidget::headerActions()
{
    auto* button = new QPushButton();
    button->setObjectName("panePopOut");
    button->setFixedSize(20, 20);
    button->setFlat(true);
    button->setIcon(QIcon(":/icons/pop-out.svg"));
    button->setIconSize(QSize(14, 14));
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip("Move to a floating player");
    button->setStyleSheet(
        "QPushButton { border: none; padding: 2px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 3px; }");
    connect(button, &QPushButton::clicked, this, [this] {
        moveToOwnWindow({});
        emit closeRequested();  // Nothing is left to show
    });
    return {button};
}

bool EmbeddedPlayerWidget::moveToOwnWindow(const QPoint& globalPos)
{
    m_player->disconnect(this);
    m_player->setControlsTop(0);  // In full screen they are below the pane's header
    StreamPlayerManager::instance()->popOut(m_player, globalPos);
    return true;
}

void EmbeddedPlayerWidget::play()
{
    m_player->play();
}

void EmbeddedPlayerWidget::stop()
{
    m_player->stop();
}

bool EmbeddedPlayerWidget::isPlaying() const
{
    return m_player->isPlaying();
}

void EmbeddedPlayerWidget::setMuted(bool muted)
{
    m_player->setMuted(muted);
}

bool EmbeddedPlayerWidget::isMuted() const
{
    return m_player->isMuted();
}

void EmbeddedPlayerWidget::setVolume(float volume)
{
    m_player->setVolume(volume);
}

float EmbeddedPlayerWidget::volume() const
{
    return m_player->volume();
}

DropZone EmbeddedPlayerWidget::detectDropZone(const QPoint& pos) const
{
    const int w = width();
    const int h = height();
    const int edgeSize = qMin(w, h) / 4;

    if (pos.x() < edgeSize) return DropZone::Left;
    if (pos.x() > w - edgeSize) return DropZone::Right;
    if (pos.y() < edgeSize) return DropZone::Top;
    if (pos.y() > h - edgeSize) return DropZone::Bottom;
    return DropZone::Center;
}

void EmbeddedPlayerWidget::updateDropZoneOverlay()
{
    if (m_currentDropZone == DropZone::None) {
        m_dropZoneOverlay->hide();
        return;
    }

    const int w = width();
    const int h = height();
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
            m_dropZoneOverlay->hide();
            return;
    }

    m_dropZoneOverlay->setGeometry(zoneRect);
    m_dropZoneOverlay->setStyleSheet(
        "background-color: rgba(100, 149, 237, 120);"
        "border: 2px solid rgb(100, 149, 237);"
    );
    m_dropZoneOverlay->raise();
    m_dropZoneOverlay->show();
}

void EmbeddedPlayerWidget::dragEnterEvent(QDragEnterEvent* event)
{
    if (ViewDrag::accepts(event->mimeData())) {
        event->acceptProposedAction();
        m_currentDropZone = detectDropZone(event->position().toPoint());
        updateDropZoneOverlay();
    }
}

void EmbeddedPlayerWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (ViewDrag::accepts(event->mimeData())) {
        event->acceptProposedAction();
        DropZone newZone = detectDropZone(event->position().toPoint());
        if (newZone != m_currentDropZone) {
            m_currentDropZone = newZone;
            updateDropZoneOverlay();
        }
    }
}

void EmbeddedPlayerWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_currentDropZone = DropZone::None;
    updateDropZoneOverlay();
}

void EmbeddedPlayerWidget::dropEvent(QDropEvent* event)
{
    DropZone zone = detectDropZone(event->position().toPoint());
    m_currentDropZone = DropZone::None;
    updateDropZoneOverlay();
    emit dropReceived(event, zone);
}

void EmbeddedPlayerWidget::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);
    // Drop zone visualization is handled by m_dropZoneOverlay widget
}
