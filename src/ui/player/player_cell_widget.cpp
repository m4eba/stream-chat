#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "opengl_video_widget.h"
#include "services/settings_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QStyle>
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDataStream>
#include <QMimeData>
#include <QIcon>

const int PlayerCellWidget::CONTROLS_HIDE_DELAY;
const int PlayerCellWidget::DROP_ZONE_SIZE;

PlayerCellWidget::PlayerCellWidget(const Channel& channel, PlatformType platform,
                                     StreamPlayerWindow* parentWindow, QWidget* parent)
    : QWidget(parent)
    , m_parentWindow(parentWindow)
    , m_channel(channel)
    , m_platform(platform)
    , m_mediaPlayer(new QMediaPlayer(this))
    , m_audioOutput(new QAudioOutput(this))
    , m_videoWidget(new OpenGLVideoWidget(this))
    , m_videoApi(new TwitchVideoApi(this))
    , m_kickVideoApi(new KickVideoApi(this))
    , m_hideControlsTimer(new QTimer(this))
{
    setupUi();
    setupConnections();

    // Set OAuth token if available
    QString videoToken = SettingsManager::instance()->twitchVideoToken();
    if (!videoToken.isEmpty()) {
        m_videoApi->setOAuthVideoToken(videoToken);
    }

    // Register for auto-mute by default
    StreamPlayerManager::instance()->registerAutoMuteCell(this);

    // Start fetching the stream
    fetchStream();
}

PlayerCellWidget::~PlayerCellWidget()
{
    StreamPlayerManager::instance()->unregisterAutoMuteCell(this);
    m_mediaPlayer->stop();
}

void PlayerCellWidget::setupUi()
{
    setMinimumSize(160, 90);
    setAttribute(Qt::WA_Hover);
    setMouseTracking(true);
    setAcceptDrops(true); // Accept drops and forward to parent window

    // Main layout
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Video widget fills the cell - using custom OpenGL widget
    layout->addWidget(m_videoWidget);
    m_mediaPlayer->setVideoSink(m_videoWidget->videoSink());
    m_mediaPlayer->setAudioOutput(m_audioOutput);
    m_audioOutput->setVolume(0.5f);
    m_audioOutput->setMuted(false); // Start unmuted

    // Controls overlay - child widget positioned over video
    m_controlsOverlay = new QWidget(this);
    m_controlsOverlay->setObjectName("controlsOverlay");
    m_controlsOverlay->setStyleSheet(R"(
        #controlsOverlay {
            background: transparent;
        }
        #topBar {
            background-color: rgba(0, 0, 0, 180);
        }
        #bottomBar {
            background-color: rgba(0, 0, 0, 180);
        }
        QLabel {
            color: white;
            font-weight: bold;
        }
        QComboBox {
            background: rgba(0,0,0,200);
            color: white;
            border: 1px solid rgba(255,255,255,100);
            border-radius: 4px;
            padding: 2px 6px;
            min-width: 60px;
        }
        QComboBox::drop-down {
            border: none;
        }
        QComboBox::down-arrow {
            image: none;
        }
        QSlider::groove:horizontal {
            background: rgba(255,255,255,100);
            height: 4px;
            border-radius: 2px;
        }
        QSlider::handle:horizontal {
            background: white;
            width: 12px;
            margin: -4px 0;
            border-radius: 6px;
        }
        QSlider::sub-page:horizontal {
            background: #9147ff;
            border-radius: 2px;
        }
    )");

    QVBoxLayout* overlayLayout = new QVBoxLayout(m_controlsOverlay);
    overlayLayout->setContentsMargins(0, 0, 0, 0);
    overlayLayout->setSpacing(0);

    // Top bar
    m_topBar = new QWidget();
    m_topBar->setObjectName("topBar");
    m_topBar->setFixedHeight(40);
    QHBoxLayout* topLayout = new QHBoxLayout(m_topBar);
    topLayout->setContentsMargins(8, 4, 8, 4);

    m_channelLabel = new QLabel(m_channel.displayName());
    m_channelLabel->setCursor(Qt::OpenHandCursor);
    m_channelLabel->installEventFilter(this);  // For drag initiation
    topLayout->addWidget(m_channelLabel);
    topLayout->addStretch();

    m_closeButton = new QPushButton();
    m_closeButton->setObjectName("closeButton");
    m_closeButton->setToolTip("Close stream");
    m_closeButton->setFixedSize(28, 28);
    m_closeButton->setIcon(QIcon(":/icons/close.svg"));
    m_closeButton->setIconSize(QSize(16, 16));
    m_closeButton->setAutoFillBackground(true);
    m_closeButton->setStyleSheet(
        "QPushButton { background-color: rgba(100, 100, 100, 0.6); border: none; border-radius: 4px; }"
        "QPushButton:hover { background-color: rgba(204, 0, 0, 0.8); }"
    );
    topLayout->addWidget(m_closeButton);

    overlayLayout->addWidget(m_topBar);

    // Center area (loading/error) - transparent so video shows through
    QWidget* centerWidget = new QWidget();
    centerWidget->setAttribute(Qt::WA_TranslucentBackground);
    centerWidget->setStyleSheet("background: transparent;");
    QVBoxLayout* centerLayout = new QVBoxLayout(centerWidget);
    centerLayout->setAlignment(Qt::AlignCenter);

    m_loadingLabel = new QLabel("Loading...");
    m_loadingLabel->setAlignment(Qt::AlignCenter);
    m_loadingLabel->setStyleSheet("font-size: 16px; background: transparent; text-shadow: 1px 1px 2px black;");
    centerLayout->addWidget(m_loadingLabel);

    m_errorLabel = new QLabel();
    m_errorLabel->setAlignment(Qt::AlignCenter);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet("color: #ff6b6b; background: transparent; text-shadow: 1px 1px 2px black;");
    m_errorLabel->hide();
    centerLayout->addWidget(m_errorLabel);

    overlayLayout->addWidget(centerWidget, 1);

    // Bottom bar
    QWidget* bottomBar = new QWidget();
    bottomBar->setObjectName("bottomBar");
    bottomBar->setFixedHeight(50);
    QHBoxLayout* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(8, 4, 8, 8);
    bottomLayout->setSpacing(8);

    // Play/Pause button
    m_playPauseButton = new QPushButton(); 
    m_playPauseButton->setObjectName("playPauseButton");
    m_playPauseButton->setToolTip("Pause");
    m_playPauseButton->setFixedSize(32, 32);
    m_playPauseButton->setIcon(QIcon(":/icons/pause.svg"));
    m_playPauseButton->setIconSize(QSize(20, 20));
    m_playPauseButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    bottomLayout->addWidget(m_playPauseButton);

    // Small volume mute button - individual mute without affecting auto-mute group
    m_volumeMuteButton = new QPushButton();
    m_volumeMuteButton->setObjectName("volumeMuteButton");
    m_volumeMuteButton->setToolTip("Mute/unmute (without affecting other streams)");
    m_volumeMuteButton->setFixedSize(28, 28);
    // Determine initial icon based on auto-mute state which defaults to unmuted for new cell usually
    // But constructor sets volume 0.5f and unmuted.
    m_volumeMuteButton->setIcon(QIcon(":/icons/volume-high.svg"));
    m_volumeMuteButton->setIconSize(QSize(18, 18));
    m_volumeMuteButton->setAutoFillBackground(true);
    m_volumeMuteButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    bottomLayout->addWidget(m_volumeMuteButton);

    // Auto-mute toggle (small) - removes this cell from auto-mute group
    m_autoMuteButton = new QPushButton();
    m_autoMuteButton->setObjectName("autoMuteButton");
    m_autoMuteButton->setToolTip("Toggle auto-mute participation (Linked)");
    m_autoMuteButton->setFixedSize(28, 28);
    m_autoMuteButton->setCheckable(true);
    m_autoMuteButton->setChecked(true);
    m_autoMuteButton->setIcon(QIcon(":/icons/link.svg"));
    m_autoMuteButton->setIconSize(QSize(16, 16));
    m_autoMuteButton->setAutoFillBackground(true);
    m_autoMuteButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:checked { background-color: rgba(145, 71, 255, 0.3); border-radius: 4px; }"
        "QPushButton:!checked { background-color: transparent; border-radius: 4px; opacity: 0.5; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
    );
    bottomLayout->addWidget(m_autoMuteButton);

    // Volume slider
    m_volumeSlider = new QSlider(Qt::Horizontal);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(50);
    m_volumeSlider->setFixedWidth(80);
    bottomLayout->addWidget(m_volumeSlider);

    bottomLayout->addStretch();

    // Quality selector
    m_qualityCombo = new QComboBox();
    m_qualityCombo->setToolTip("Stream quality");
    bottomLayout->addWidget(m_qualityCombo);

    overlayLayout->addWidget(bottomBar);

    // Stack video widget at bottom, overlay on top
    m_videoWidget->stackUnder(m_controlsOverlay);
    // Initially hide controls
    m_controlsOverlay->hide();

    // Persistent mute indicator - child widget, always visible when muted
    m_persistentMuteIndicator = new QPushButton(this);
    m_persistentMuteIndicator->setObjectName("persistentMuteIndicator");
    m_persistentMuteIndicator->setText(""); 
    m_persistentMuteIndicator->setIcon(QIcon(":/icons/volume-mute.svg"));
    m_persistentMuteIndicator->setIconSize(QSize(20, 20));
    m_persistentMuteIndicator->setToolTip("Click to unmute (will mute all other streams)");
    m_persistentMuteIndicator->setFixedSize(36, 36);
    m_persistentMuteIndicator->setCursor(Qt::PointingHandCursor);
    m_persistentMuteIndicator->setStyleSheet(
        "QPushButton { background-color: rgba(204, 0, 0, 0.8); border: none; border-radius: 18px; }"
        "QPushButton:hover { background-color: #9147ff; }"
    );
    m_persistentMuteIndicator->hide(); // Hidden by default (starts unmuted)
    m_persistentMuteIndicator->raise();

    m_hideControlsTimer->setSingleShot(true);

    // Create drop zone overlay (hidden by default)
    m_dropZoneOverlay = new QWidget(this);
    m_dropZoneOverlay->setObjectName("dropZoneOverlay");
    m_dropZoneOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropZoneOverlay->hide();

    // Semi-transparent background
    m_dropZoneOverlay->setStyleSheet("background-color: rgba(0, 0, 0, 100);");

    auto createDropZone = [this](const QString& text) -> QWidget* {
        QWidget* zone = new QWidget(m_dropZoneOverlay);
        zone->setAttribute(Qt::WA_TransparentForMouseEvents);
        QVBoxLayout* layout = new QVBoxLayout(zone);
        layout->setContentsMargins(4, 4, 4, 4);
        QLabel* label = new QLabel(text);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet("color: white; font-weight: bold; font-size: 11px; background: transparent; border: none;");
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(label);
        return zone;
    };

    // Replace zone (center)
    m_dropZoneReplace = createDropZone("Replace");

    // Right zone
    m_dropZoneRight = createDropZone("→");

    // Bottom zone
    m_dropZoneBottom = createDropZone("↓");

    // Left zone
    m_dropZoneLeft = createDropZone("←");

    // Top zone
    m_dropZoneTop = createDropZone("↑");
}

void PlayerCellWidget::setupConnections()
{
    connect(m_videoApi, &TwitchVideoApi::streamPlaylistReceived,
            this, &PlayerCellWidget::onStreamPlaylistReceived);
    connect(m_videoApi, &TwitchVideoApi::errorOccurred,
            this, &PlayerCellWidget::onPlaylistError);

    connect(m_kickVideoApi, &KickVideoApi::streamPlaylistReceived,
            this, &PlayerCellWidget::onStreamPlaylistReceived);
    connect(m_kickVideoApi, &KickVideoApi::errorOccurred,
            this, &PlayerCellWidget::onPlaylistError);

    connect(m_mediaPlayer, &QMediaPlayer::mediaStatusChanged,
            this, &PlayerCellWidget::onMediaStatusChanged);
    connect(m_mediaPlayer, &QMediaPlayer::playbackStateChanged,
            this, [this](QMediaPlayer::PlaybackState){ updatePlayPauseButton(); });
    connect(m_mediaPlayer, &QMediaPlayer::errorOccurred,
            this, &PlayerCellWidget::onMediaErrorOccurred);


    connect(m_closeButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onCloseClicked);
    connect(m_playPauseButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onPlayPauseClicked);
    connect(m_volumeMuteButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onVolumeMuteClicked);
    connect(m_autoMuteButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onAutoMuteClicked);
    connect(m_volumeSlider, &QSlider::valueChanged,
            this, &PlayerCellWidget::onVolumeChanged);
    connect(m_qualityCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PlayerCellWidget::onQualityChanged);

    connect(m_hideControlsTimer, &QTimer::timeout,
            this, &PlayerCellWidget::hideControls);

    // Connect persistent mute indicator to unmute action (same as main mute button)
    connect(m_persistentMuteIndicator, &QPushButton::clicked,
            this, &PlayerCellWidget::onMuteClicked);
}

void PlayerCellWidget::fetchStream()
{
    qCDebug(lcPlayer) << "[Player] fetchStream called for channel:" << m_channel.name() << "platform:" << static_cast<int>(m_platform);
    m_loadingLabel->setText("Fetching stream...");
    m_loadingLabel->show();
    m_errorLabel->hide();

    if (m_platform == PlatformType::Twitch) {
        qCDebug(lcPlayer) << "[Player] Calling getStreamPlaylist for:" << m_channel.name();
        m_videoApi->getStreamPlaylist(m_channel.name());
    } else if (m_platform == PlatformType::Kick) {
        qCDebug(lcPlayer) << "[Player] Calling getStreamPlaylist (Kick) for:" << m_channel.name();
        m_kickVideoApi->getStreamPlaylist(m_channel.name());
    } else {
        qCDebug(lcPlayer) << "[Player] Non-supported platform, showing error";
        showError("Only Twitch and Kick streams are currently supported");
    }
}

void PlayerCellWidget::onStreamPlaylistReceived(const QString& channelName, const QList<StreamQuality>& qualities)
{
    if (channelName.toLower() != m_channel.name().toLower()) {
        return;
    }

    m_qualities = qualities;
    m_qualityCombo->clear();

    for (const auto& q : qualities) {
        QString label = q.quality;
        if (!q.resolution.isEmpty()) {
            label += QString(" (%1)").arg(q.resolution);
        }
        m_qualityCombo->addItem(label);
    }

    // Select highest quality by default
    if (!qualities.isEmpty()) {
        m_currentQualityIndex = 0;
        m_qualityCombo->setCurrentIndex(0);
        play();
    }
}

void PlayerCellWidget::onPlaylistError(const QString& error)
{
    showError(error);
}

void PlayerCellWidget::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    switch (status) {
        case QMediaPlayer::LoadingMedia:
            m_loadingLabel->setText("Loading stream...");
            m_loadingLabel->show();
            break;
        case QMediaPlayer::BufferingMedia:
            m_loadingLabel->setText("Buffering...");
            m_loadingLabel->show();
            break;
        case QMediaPlayer::BufferedMedia:
        case QMediaPlayer::LoadedMedia:
            m_loadingLabel->hide();
            break;
        case QMediaPlayer::EndOfMedia:
            // Stream ended, try to reconnect
            QTimer::singleShot(5000, this, &PlayerCellWidget::fetchStream);
            break;
        case QMediaPlayer::InvalidMedia:
            showError("Invalid media format");
            break;
        default:
            break;
    }
}

void PlayerCellWidget::onMediaErrorOccurred(QMediaPlayer::Error error, const QString& message)
{
    Q_UNUSED(error)
    showError(message);
}

void PlayerCellWidget::onMuteClicked()
{
    if (isMuted()) {
        // Unmute this and mute all others
        setMuted(false);
        if (m_inAutoMuteGroup) {
            emit muteAllOthersRequested();
            StreamPlayerManager::instance()->muteAllExcept(this);
        }
    } else {
        // Just mute this
        setMuted(true);
    }
}

void PlayerCellWidget::onPlayPauseClicked()
{
    if (isPlaying()) {
        m_mediaPlayer->pause();
    } else {
        play();
    }
    updatePlayPauseButton();
}

void PlayerCellWidget::updatePlayPauseButton()
{
    if (isPlaying()) {
        m_playPauseButton->setIcon(QIcon(":/icons/pause.svg"));
        m_playPauseButton->setToolTip("Pause");
    } else {
        m_playPauseButton->setIcon(QIcon(":/icons/play.svg"));
        m_playPauseButton->setToolTip("Play");
    }
}

void PlayerCellWidget::onVolumeMuteClicked()
{
    // Toggle mute without affecting other streams (individual mute)
    setMuted(!isMuted());
}

void PlayerCellWidget::onAutoMuteClicked()
{
    setInAutoMuteGroup(m_autoMuteButton->isChecked());
}

void PlayerCellWidget::onCloseClicked()
{
    emit closeRequested();
}

void PlayerCellWidget::onVolumeChanged(int value)
{
    setVolume(value / 100.0f);
}

void PlayerCellWidget::onQualityChanged(int index)
{
    if (index >= 0 && index < m_qualities.size()) {
        m_currentQualityIndex = index;
        bool wasPlaying = isPlaying();
        if (wasPlaying) {
            stop();
            play();
        }
    }
}

void PlayerCellWidget::setEmbeddedMode(bool embedded)
{
    m_embedded = embedded;
    if (embedded) {
        // Hide the top bar (SplitPaneHeader will handle channel name/close)
        m_topBar->hide();
        m_closeButton->hide();
        // Disable drops - SplitPane handles drop zones
        setAcceptDrops(false);
    } else {
        m_topBar->show();
        m_closeButton->show();
        setAcceptDrops(true);
    }
}

void PlayerCellWidget::hideControls()
{
    m_controlsVisible = false;
    m_controlsOverlay->hide();
}

void PlayerCellWidget::showError(const QString& message)
{
    m_loadingLabel->hide();
    m_errorLabel->setText(message);
    m_errorLabel->show();
}

void PlayerCellWidget::enterEvent(QEnterEvent* event)
{
    Q_UNUSED(event)
    m_controlsVisible = true;
    m_controlsOverlay->setGeometry(rect());
    m_controlsOverlay->show();
    m_controlsOverlay->raise();
    m_persistentMuteIndicator->raise();
    m_hideControlsTimer->stop();
}

void PlayerCellWidget::leaveEvent(QEvent* event)
{
    Q_UNUSED(event)
    m_hideControlsTimer->start(CONTROLS_HIDE_DELAY);
}

void PlayerCellWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    m_controlsOverlay->setGeometry(rect());
    m_controlsOverlay->raise();

    // Position persistent mute indicator in upper right corner
    int margin = 8;
    int x = width() - m_persistentMuteIndicator->width() - margin;
    int y = margin;
    m_persistentMuteIndicator->move(x, y);
    m_persistentMuteIndicator->raise();
}

bool PlayerCellWidget::eventFilter(QObject* obj, QEvent* event)
{
    // Handle drag from channel label
    if (obj == m_channelLabel) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                m_dragStartPos = mouseEvent->pos();
            }
        } else if (event->type() == QEvent::MouseMove) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->buttons() & Qt::LeftButton) {
                int distance = (mouseEvent->pos() - m_dragStartPos).manhattanLength();
                if (distance >= QApplication::startDragDistance()) {
                    // Start drag
                    QDrag* drag = new QDrag(this);
                    QMimeData* mimeData = new QMimeData;

                    // Serialize video data: platform, channelId, accountId, channelName
                    QByteArray data;
                    QDataStream stream(&data, QIODevice::WriteOnly);
                    stream << static_cast<int>(m_platform)
                           << m_channel.id()
                           << 0  // accountId (not used for video playback)
                           << m_channel.displayName();

                    mimeData->setData("application/x-streamchat-video", data);
                    drag->setMimeData(mimeData);

                    m_channelLabel->setCursor(Qt::ClosedHandCursor);
                    Qt::DropAction result = drag->exec(Qt::MoveAction | Qt::CopyAction);
                    m_channelLabel->setCursor(Qt::OpenHandCursor);

                    // If dropped on a valid target, emit signal to remove this cell
                    if (result == Qt::MoveAction) {
                        qCDebug(lcPlayer) << "[Player] Drag completed with MoveAction, emitting draggedOut";
                        emit draggedOut();
                    }
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void PlayerCellWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
}

void PlayerCellWidget::dragEnterEvent(QDragEnterEvent* event)
{
    // In embedded mode, let the parent SplitPane handle drops
    if (m_embedded) {
        event->ignore();
        return;
    }

    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();
        updateDropZoneOverlay(event->position().toPoint());
    }
}

void PlayerCellWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (m_embedded) {
        event->ignore();
        return;
    }

    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();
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

    DropZone zone = dropZoneAt(event->position().toPoint());
    qCDebug(lcPlayer) << "[Player] Drop zone:" << static_cast<int>(zone) << "for" << channelName;

    switch (zone) {
        case DropZone::Right:
            m_parentWindow->expandRight(channel, platform);
            break;
        case DropZone::Bottom:
            m_parentWindow->expandBottom(channel, platform);
            break;
        case DropZone::Left:
            m_parentWindow->expandLeft(channel, platform);
            break;
        case DropZone::Top:
            m_parentWindow->expandTop(channel, platform);
            break;
        case DropZone::Replace:
        default:
            m_parentWindow->replaceStream(m_gridRow, m_gridCol, channel, platform);
            break;
    }

    event->acceptProposedAction();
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

bool PlayerCellWidget::isMuted() const
{
    return m_audioOutput->isMuted();
}

void PlayerCellWidget::setMuted(bool muted)
{
    m_audioOutput->setMuted(muted);
    
    // Update small volume mute button in bottom bar
    m_volumeMuteButton->setIcon(muted ? QIcon(":/icons/volume-mute.svg") : QIcon(":/icons/volume-high.svg"));
    m_volumeMuteButton->setStyleSheet(muted
        ? "QPushButton { background-color: transparent; border: none; } QPushButton:hover { background-color: rgba(255, 0, 0, 0.2); border-radius: 4px; }"
        : "QPushButton { background-color: transparent; border: none; } QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }");
    
    // Show/hide persistent mute indicator
    m_persistentMuteIndicator->setVisible(muted);
}

float PlayerCellWidget::volume() const
{
    return m_audioOutput->volume();
}

void PlayerCellWidget::setVolume(float volume)
{
    m_audioOutput->setVolume(volume);
    m_volumeSlider->blockSignals(true);
    m_volumeSlider->setValue(qRound(volume * 100));
    m_volumeSlider->blockSignals(false);
}

void PlayerCellWidget::setInAutoMuteGroup(bool inGroup)
{
    m_inAutoMuteGroup = inGroup;
    m_autoMuteButton->setChecked(inGroup);
    m_autoMuteButton->setToolTip(QString("Toggle auto-mute participation (currently: %1)")
                                  .arg(inGroup ? "ON" : "OFF"));

    if (inGroup) {
        StreamPlayerManager::instance()->registerAutoMuteCell(this);
    } else {
        StreamPlayerManager::instance()->unregisterAutoMuteCell(this);
    }
}

void PlayerCellWidget::setGridPosition(int row, int col, int totalRows, int totalCols)
{
    m_gridRow = row;
    m_gridCol = col;
    if (totalRows != -1) m_gridRows = totalRows;
    if (totalCols != -1) m_gridCols = totalCols;
}

void PlayerCellWidget::play()
{
    if (m_currentQualityIndex >= 0 && m_currentQualityIndex < m_qualities.size()) {
        m_loadingLabel->setText("Starting playback...");
        m_loadingLabel->show();
        m_mediaPlayer->setSource(QUrl(m_qualities[m_currentQualityIndex].url));
        m_mediaPlayer->play();
    }
}

void PlayerCellWidget::stop()
{
    m_mediaPlayer->stop();
}

bool PlayerCellWidget::isPlaying() const
{
    return m_mediaPlayer->playbackState() == QMediaPlayer::PlayingState;
}

void PlayerCellWidget::updateControlsVisibility()
{
    m_controlsOverlay->setVisible(m_controlsVisible);
}
