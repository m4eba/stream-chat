#include "player_cell_widget.h"
#include "stream_player_window.h"
#include "services/settings_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QStyle>
#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>

const int PlayerCellWidget::CONTROLS_HIDE_DELAY;

PlayerCellWidget::PlayerCellWidget(const Channel& channel, PlatformType platform,
                                     StreamPlayerWindow* parentWindow, QWidget* parent)
    : QWidget(parent)
    , m_parentWindow(parentWindow)
    , m_channel(channel)
    , m_platform(platform)
    , m_mediaPlayer(new QMediaPlayer(this))
    , m_audioOutput(new QAudioOutput(this))
    , m_videoWidget(new QVideoWidget(this))
    , m_videoApi(new TwitchVideoApi(this))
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

    // Video widget fills the cell
    m_videoWidget->setAttribute(Qt::WA_TransparentForMouseEvents); // Let mouse events pass through to parent
    layout->addWidget(m_videoWidget);
    m_mediaPlayer->setVideoOutput(m_videoWidget);
    m_mediaPlayer->setAudioOutput(m_audioOutput);
    m_audioOutput->setVolume(0.5f);
    m_audioOutput->setMuted(true); // Start muted

    // Controls overlay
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
    topLayout->addWidget(m_channelLabel);
    topLayout->addStretch();

    // Main mute button in upper right - clicking unmutes this and mutes all others
    m_muteButton = new QPushButton("M");
    m_muteButton->setObjectName("muteButton");
    m_muteButton->setToolTip("Unmute (will mute all other streams)");
    m_muteButton->setFixedSize(28, 28);
    m_muteButton->setStyleSheet(
        "#muteButton { background-color: #cc0000; border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 14px; }"
        "#muteButton:hover { background-color: #ff0000; }"
    );
    topLayout->addWidget(m_muteButton);

    m_closeButton = new QPushButton("X");
    m_closeButton->setObjectName("closeButton");
    m_closeButton->setToolTip("Close stream");
    m_closeButton->setFixedSize(24, 24);
    m_closeButton->setStyleSheet(
        "#closeButton { background-color: rgba(100,100,100,200); border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 14px; }"
        "#closeButton:hover { background-color: #cc0000; }"
    );
    topLayout->addWidget(m_closeButton);

    overlayLayout->addWidget(m_topBar);

    // Center area (loading/error)
    QWidget* centerWidget = new QWidget();
    QVBoxLayout* centerLayout = new QVBoxLayout(centerWidget);
    centerLayout->setAlignment(Qt::AlignCenter);

    m_loadingLabel = new QLabel("Loading...");
    m_loadingLabel->setAlignment(Qt::AlignCenter);
    m_loadingLabel->setStyleSheet("font-size: 16px;");
    centerLayout->addWidget(m_loadingLabel);

    m_errorLabel = new QLabel();
    m_errorLabel->setAlignment(Qt::AlignCenter);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet("color: #ff6b6b;");
    m_errorLabel->hide();
    centerLayout->addWidget(m_errorLabel);

    overlayLayout->addWidget(centerWidget, 1);

    // Bottom bar
    QWidget* bottomBar = new QWidget();
    bottomBar->setObjectName("bottomBar");
    bottomBar->setFixedHeight(50);
    QHBoxLayout* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(8, 4, 8, 8);

    // Small volume mute button - individual mute without affecting auto-mute group
    m_volumeMuteButton = new QPushButton("V");
    m_volumeMuteButton->setObjectName("volumeMuteButton");
    m_volumeMuteButton->setToolTip("Mute/unmute (without affecting other streams)");
    m_volumeMuteButton->setFixedSize(24, 24);
    m_volumeMuteButton->setStyleSheet(
        "#volumeMuteButton { background-color: rgba(100,100,100,200); border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 12px; }"
        "#volumeMuteButton:hover { background-color: rgba(150,150,150,220); }"
    );
    bottomLayout->addWidget(m_volumeMuteButton);

    // Auto-mute toggle (small) - removes this cell from auto-mute group
    m_autoMuteButton = new QPushButton("AM");
    m_autoMuteButton->setObjectName("autoMuteButton");
    m_autoMuteButton->setToolTip("Toggle auto-mute participation (currently: ON)");
    m_autoMuteButton->setFixedSize(28, 20);
    m_autoMuteButton->setCheckable(true);
    m_autoMuteButton->setChecked(true);
    m_autoMuteButton->setStyleSheet(
        "#autoMuteButton { background-color: #9147ff; border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 10px; }"
        "#autoMuteButton:hover { background-color: #a970ff; }"
        "#autoMuteButton:checked { background-color: #9147ff; }"
        "#autoMuteButton:!checked { background-color: rgba(100,100,100,200); }"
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
    m_videoWidget->lower();
    m_controlsOverlay->raise();
    // Initially hide controls
    m_controlsOverlay->hide();

    // Persistent mute indicator - always visible in upper right when muted
    m_persistentMuteIndicator = new QPushButton(this);
    m_persistentMuteIndicator->setObjectName("persistentMuteIndicator");
    m_persistentMuteIndicator->setText("M");
    m_persistentMuteIndicator->setToolTip("Click to unmute (will mute all other streams)");
    m_persistentMuteIndicator->setFixedSize(36, 36);
    m_persistentMuteIndicator->setCursor(Qt::PointingHandCursor);
    m_persistentMuteIndicator->setStyleSheet(R"(
        QPushButton#persistentMuteIndicator {
            background: rgba(255, 0, 0, 0.7);
            border: none;
            border-radius: 18px;
            color: white;
            font-size: 16px;
            font-weight: bold;
        }
        QPushButton#persistentMuteIndicator:hover {
            background: rgba(145, 71, 255, 0.9);
        }
    )");
    m_persistentMuteIndicator->show(); // Visible by default (starts muted)
    m_persistentMuteIndicator->raise(); // Ensure it's on top of video widget
    qDebug() << "[Player] Persistent mute indicator created, visible:" << m_persistentMuteIndicator->isVisible()
             << "geometry:" << m_persistentMuteIndicator->geometry();

    m_hideControlsTimer->setSingleShot(true);
}

void PlayerCellWidget::setupConnections()
{
    connect(m_videoApi, &TwitchVideoApi::streamPlaylistReceived,
            this, &PlayerCellWidget::onStreamPlaylistReceived);
    connect(m_videoApi, &TwitchVideoApi::errorOccurred,
            this, &PlayerCellWidget::onPlaylistError);

    connect(m_mediaPlayer, &QMediaPlayer::mediaStatusChanged,
            this, &PlayerCellWidget::onMediaStatusChanged);
    connect(m_mediaPlayer, &QMediaPlayer::errorOccurred,
            this, &PlayerCellWidget::onMediaErrorOccurred);

    connect(m_closeButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onCloseClicked);
    connect(m_muteButton, &QPushButton::clicked,
            this, &PlayerCellWidget::onMuteClicked);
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
    qDebug() << "[Player] fetchStream called for channel:" << m_channel.name() << "platform:" << static_cast<int>(m_platform);
    m_loadingLabel->setText("Fetching stream...");
    m_loadingLabel->show();
    m_errorLabel->hide();

    if (m_platform == PlatformType::Twitch) {
        qDebug() << "[Player] Calling getStreamPlaylist for:" << m_channel.name();
        m_videoApi->getStreamPlaylist(m_channel.name());
    } else {
        qDebug() << "[Player] Non-Twitch platform, showing error";
        showError("Only Twitch streams are currently supported");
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
    m_controlsOverlay->show();
    m_controlsOverlay->raise(); // Ensure overlay is on top of video
    m_persistentMuteIndicator->raise(); // Keep mute indicator on top
    m_hideControlsTimer->stop();
    qDebug() << "[Player] enterEvent - showing controls overlay";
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
    m_controlsOverlay->raise(); // Ensure overlay stays on top

    // Position persistent mute indicator in upper right corner
    int margin = 8;
    int x = width() - m_persistentMuteIndicator->width() - margin;
    int y = margin;
    m_persistentMuteIndicator->move(x, y);
    m_persistentMuteIndicator->raise(); // Ensure it's on top
    qDebug() << "[Player] resizeEvent - widget size:" << size()
             << "mute indicator pos:" << x << y
             << "visible:" << m_persistentMuteIndicator->isVisible();
}

void PlayerCellWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
}

void PlayerCellWidget::dragEnterEvent(QDragEnterEvent* event)
{
    // Forward to parent window
    if (m_parentWindow) {
        // Map position to parent coordinates
        QDragEnterEvent parentEvent(
            m_parentWindow->mapFromGlobal(mapToGlobal(event->position().toPoint())),
            event->dropAction(),
            event->mimeData(),
            event->buttons(),
            event->modifiers()
        );
        QApplication::sendEvent(m_parentWindow, &parentEvent);
        if (parentEvent.isAccepted()) {
            event->acceptProposedAction();
        }
    }
}

void PlayerCellWidget::dragMoveEvent(QDragMoveEvent* event)
{
    // Forward to parent window
    if (m_parentWindow) {
        QDragMoveEvent parentEvent(
            m_parentWindow->mapFromGlobal(mapToGlobal(event->position().toPoint())),
            event->dropAction(),
            event->mimeData(),
            event->buttons(),
            event->modifiers()
        );
        QApplication::sendEvent(m_parentWindow, &parentEvent);
        if (parentEvent.isAccepted()) {
            event->acceptProposedAction();
        }
    }
}

void PlayerCellWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    // Forward to parent window
    if (m_parentWindow) {
        QApplication::sendEvent(m_parentWindow, event);
    }
}

void PlayerCellWidget::dropEvent(QDropEvent* event)
{
    qDebug() << "[Player] PlayerCellWidget::dropEvent - forwarding to parent";
    // Forward to parent window
    if (m_parentWindow) {
        QDropEvent parentEvent(
            m_parentWindow->mapFromGlobal(mapToGlobal(event->position().toPoint())),
            event->dropAction(),
            event->mimeData(),
            event->buttons(),
            event->modifiers()
        );
        QApplication::sendEvent(m_parentWindow, &parentEvent);
        if (parentEvent.isAccepted()) {
            event->acceptProposedAction();
        }
    }
}

bool PlayerCellWidget::isMuted() const
{
    return m_audioOutput->isMuted();
}

void PlayerCellWidget::setMuted(bool muted)
{
    m_audioOutput->setMuted(muted);
    // Update main mute button in top-right (M=muted, shows red when muted)
    m_muteButton->setText("M");
    m_muteButton->setStyleSheet(muted
        ? "#muteButton { background-color: #cc0000; border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 14px; } #muteButton:hover { background-color: #ff0000; }"
        : "#muteButton { background-color: #00aa00; border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 14px; } #muteButton:hover { background-color: #00cc00; }");
    m_muteButton->setToolTip(muted ? "Unmute and mute all other streams" : "Mute");
    // Update small volume mute button in bottom bar
    m_volumeMuteButton->setText("V");
    m_volumeMuteButton->setStyleSheet(muted
        ? "#volumeMuteButton { background-color: #aa4444; border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 12px; } #volumeMuteButton:hover { background-color: #cc6666; }"
        : "#volumeMuteButton { background-color: rgba(100,100,100,200); border: none; border-radius: 4px; color: white; font-weight: bold; font-size: 12px; } #volumeMuteButton:hover { background-color: rgba(150,150,150,220); }");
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

void PlayerCellWidget::setGridPosition(int row, int col)
{
    m_gridRow = row;
    m_gridCol = col;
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
