#include "embedded_player_widget.h"
#include "ui/player/player_cell_widget.h"
#include "core/models/channel.h"
#include <QVBoxLayout>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>

EmbeddedPlayerWidget::EmbeddedPlayerWidget(const ConnectionKey& key,
                                             const QString& channelName,
                                             QWidget* parent)
    : QWidget(parent)
    , m_key(key)
    , m_channelName(channelName)
{
    // Accept drops so we can show drop zones and forward to SplitPane
    setAcceptDrops(true);

    // Create channel from connection key
    Channel channel(key.channelId, channelName, channelName, key.platform);
    channel.setView(key.view);

    // Create player without a parent window (embedded mode)
    m_player = new PlayerCellWidget(channel, key.platform, nullptr, this);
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
}

EmbeddedPlayerWidget::~EmbeddedPlayerWidget()
{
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

bool EmbeddedPlayerWidget::isAcceptableDrag(const QMimeData* mimeData) const
{
    return mimeData->hasFormat("application/x-streamchat-channel") ||
           mimeData->hasFormat("application/x-flowtab-dbid") ||
           mimeData->hasFormat("application/x-streamchat-pane") ||
           mimeData->hasFormat("application/x-streamchat-video");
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
    if (isAcceptableDrag(event->mimeData())) {
        event->acceptProposedAction();
        m_currentDropZone = detectDropZone(event->position().toPoint());
        updateDropZoneOverlay();
    }
}

void EmbeddedPlayerWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (isAcceptableDrag(event->mimeData())) {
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
