#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "opengl_video_widget.h"
#include "services/settings_manager.h"
#include "services/channel_store.h"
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
const int PlayerCellWidget::STALL_DELAY;
const int PlayerCellWidget::RECONNECT_DELAY;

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
    , m_stallTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
{
    m_stallTimer->setSingleShot(true);
    m_stallTimer->setInterval(STALL_DELAY);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(RECONNECT_DELAY);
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
    // Qt clears the last picture when it deletes the player, which is too late for onVideoFrame()
    m_videoWidget->videoSink()->disconnect(this);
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
    connect(m_videoWidget->videoSink(), &QVideoSink::videoFrameChanged,
            this, &PlayerCellWidget::onVideoFrame);
    connect(m_stallTimer, &QTimer::timeout, this, [this] {
        if (m_mediaPlayer->playbackState() == QMediaPlayer::PausedState) return;
        showBuffering();
        m_reconnectTimer->start();
    });
    // The player doesn't recover from long interruptions, and not every stream reports its end
    connect(m_reconnectTimer, &QTimer::timeout, this, [this] {
        if (m_mediaPlayer->playbackState() != QMediaPlayer::PausedState) fetchStream();
    });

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

    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& key) {
        if (key == ChannelKey(m_platform, m_channel.id())) updateStreamInfo();
    });
    updateStreamInfo();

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

    // Reconnecting keeps the chosen quality. New streams start with the highest
    const QString chosen = m_qualities.value(m_currentQualityIndex).quality;
    m_currentQualityIndex = 0;
    for (int i = 0; i < qualities.size(); ++i)
        if (qualities[i].quality == chosen) m_currentQualityIndex = i;

    m_qualities = qualities;
    const QSignalBlocker blocker(m_qualityCombo);
    m_qualityCombo->clear();

    for (const auto& q : qualities) {
        QString label = q.quality;
        if (!q.resolution.isEmpty()) {
            label += QString(" (%1)").arg(q.resolution);
        }
        m_qualityCombo->addItem(label);
    }
    m_qualityCombo->setVisible(!qualities.isEmpty());

    if (!qualities.isEmpty()) {
        m_qualityCombo->setCurrentIndex(m_currentQualityIndex);
        play();
    }
}

void PlayerCellWidget::onPlaylistError(const QString& error)
{
    showError(error);
    // Maybe only the connection is down
    if (!error.endsWith("offline")) m_reconnectTimer->start();
}

void PlayerCellWidget::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    switch (status) {
        case QMediaPlayer::LoadingMedia:
            m_loadingLabel->setText("Loading stream...");
            m_loadingLabel->show();
            break;
        case QMediaPlayer::BufferingMedia:
            // Also reported while the video keeps running from a buffer that isn't full
            if (!m_stallTimer->isActive()) showBuffering();
            break;
        case QMediaPlayer::BufferedMedia:
        case QMediaPlayer::LoadedMedia:
            m_loadingLabel->hide();
            break;
        case QMediaPlayer::EndOfMedia:
            // Stream ended, or only interrupted
            stopStallTimers();
            QTimer::singleShot(5000, this, &PlayerCellWidget::fetchStream);
            break;
        case QMediaPlayer::InvalidMedia:
            showError("Invalid media format");
            break;
        default:
            break;
    }
}

void PlayerCellWidget::onVideoFrame(const QVideoFrame& frame)
{
    if (!frame.isValid()) return;
    m_loadingLabel->hide();
    m_reconnectTimer->stop();
    m_stallTimer->start();
}

void PlayerCellWidget::stopStallTimers()
{
    m_stallTimer->stop();
    m_reconnectTimer->stop();
}

void PlayerCellWidget::showBuffering()
{
    m_loadingLabel->setText("Buffering...");
    m_loadingLabel->show();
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
        // SplitPaneHeader has the close button
        m_closeButton->hide();
        // Disable drops - SplitPane handles drop zones
        setAcceptDrops(false);
    } else {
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
    qCDebug(lcPlayer) << "[PlayerCell] Error:" << message;
    stopStallTimers();
    m_loadingLabel->hide();
    m_errorLabel->setText(message.endsWith("offline") ? "📺 Offline" : "Can't play this stream");
    m_errorLabel->setToolTip(message);
    m_errorLabel->show();
    centerErrorLabel();
}

void PlayerCellWidget::centerErrorLabel()
{
    m_errorLabel->adjustSize();
    m_errorLabel->move(rect().center() - m_errorLabel->rect().center());
    m_errorLabel->raise();
}

void PlayerCellWidget::enterEvent(QEnterEvent* event)
{
    Q_UNUSED(event)
    m_controlsVisible = true;
    updateStreamInfo();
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
    centerErrorLabel();

    // Position persistent mute indicator in upper right corner
    int margin = 8;
    int x = width() - m_persistentMuteIndicator->width() - margin;
    int y = margin;
    m_persistentMuteIndicator->move(x, y);
    m_persistentMuteIndicator->raise();
}

void PlayerCellWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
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
        stopStallTimers();
        m_errorLabel->hide();
        m_loadingLabel->setText("Starting playback...");
        m_loadingLabel->show();
        m_mediaPlayer->setSource(QUrl(m_qualities[m_currentQualityIndex].url));
        m_mediaPlayer->play();
    }
}

void PlayerCellWidget::stop()
{
    stopStallTimers();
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
