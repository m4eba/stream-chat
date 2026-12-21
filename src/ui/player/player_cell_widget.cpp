#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "caption_overlay.h"
#include "player/mpv_widget.h"
#include "player/stream_player.h"
#include "services/settings_manager.h"
#include "services/channel_store.h"
#include "vod/vod_session.h"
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

PlayerCellWidget::PlayerCellWidget(const PlayedVideo& video, PlatformType platform,
                                     StreamPlayerWindow* parentWindow, QWidget* parent)
    : QWidget(parent)
    , m_parentWindow(parentWindow)
    , m_channel(video.channel)
    , m_platform(platform)
    , m_videoWidget(new MpvWidget(this))
    , m_player(new StreamPlayer(m_videoWidget, this))
    , m_videoApi(new TwitchVideoApi(this))
    , m_kickVideoApi(new KickVideoApi(this))
    , m_vod(video.vodId.isEmpty() ? nullptr : VodSession::get(platform, video.vodId))
    , m_hideControlsTimer(new QTimer(this))
    , m_stallTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
{
    m_stallTimer->setSingleShot(true);
    m_stallTimer->setInterval(STALL_DELAY);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(RECONNECT_DELAY);
    setupUi();
    setupVod();
    setupConnections();

    // Set OAuth token if available
    QString videoToken = SettingsManager::instance()->twitchVideoToken();
    if (!videoToken.isEmpty()) {
        m_videoApi->setOAuthVideoToken(videoToken);
    }

    // Linked before, in a player that is gone now, such as one of a tab shown again
    if (StreamPlayerManager::instance()->isLinked(m_channel)) setInAutoMuteGroup(true);

    // Start fetching the stream
    fetchStream();
}

PlayerCellWidget::~PlayerCellWidget()
{
    if (m_vod) m_vod->detach(this);
    StreamPlayerManager::instance()->unregisterAutoMuteCell(this);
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

    connect(m_player, &StreamPlayer::stateChanged, this, [this] {
        updatePlayPauseButton();
        // Paused VODs continue where they were
        m_captions->setPlaying(isPlaying() || (m_vod && m_player->state() == StreamPlayer::State::Paused));
    });
    connect(m_player, &StreamPlayer::positionChanged, this, &PlayerCellWidget::onProgress);
    connect(m_player, &StreamPlayer::failed, this, &PlayerCellWidget::showError);
    connect(m_player, &StreamPlayer::ended, this, [this] {
        stopStallTimers();
        m_loadingLabel->hide();
        if (m_vod) return;
        // Maybe it was only interrupted
        QTimer::singleShot(5000, this, &PlayerCellWidget::fetchStream);
    });
    connect(m_player, &StreamPlayer::positionChanged, m_captions, &CaptionOverlay::setPosition);
    connect(m_player, &StreamPlayer::soundDecoded, m_captions, &CaptionOverlay::addSound);
    connect(m_captions, &CaptionOverlay::soundWanted, m_player, &StreamPlayer::setSoundWanted);
    connect(m_stallTimer, &QTimer::timeout, this, [this] {
        if (m_player->state() == StreamPlayer::State::Paused) return;
        showLoading("Buffering...");
        m_reconnectTimer->start();
    });
    // The address of a stream can become invalid, and not every stream reports its end
    connect(m_reconnectTimer, &QTimer::timeout, this, [this] {
        if (m_player->state() != StreamPlayer::State::Paused) fetchStream();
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
    showLoading("Fetching stream...");
    m_errorLabel->hide();

    if (m_vod && m_platform == PlatformType::Twitch) {
        m_videoApi->getVodPlaylist(m_vod->vod().id);
    } else if (m_vod && m_platform == PlatformType::Kick) {
        m_kickVideoApi->getVodPlaylist(m_vod->vod().id);
    } else if (m_platform == PlatformType::Twitch) {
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
    showQualities(qualities);
    play();
}

void PlayerCellWidget::showLoading(const QString& text)
{
    m_loadingLabel->setText(text);
    m_loadingLabel->show();
}

void PlayerCellWidget::showQualities(const QList<StreamQuality>& qualities)
{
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

    if (!qualities.isEmpty()) m_qualityCombo->setCurrentIndex(m_currentQualityIndex);
}

void PlayerCellWidget::onPlaylistError(const QString& error)
{
    if (m_vod && m_player->state() != StreamPlayer::State::Stopped) {
        // It continues by itself when the connection is back
        showLoading("Buffering...");
        m_reconnectTimer->start();
        return;
    }
    showError(error);
    // Maybe only the connection is down
    if (!error.endsWith("offline") && !m_vod) m_reconnectTimer->start();
}

void PlayerCellWidget::onProgress()
{
    m_loadingLabel->hide();
    m_reconnectTimer->stop();
    m_stallTimer->start();
}

void PlayerCellWidget::stopStallTimers()
{
    m_stallTimer->stop();
    m_reconnectTimer->stop();
}

void PlayerCellWidget::onMuteClicked()
{
    if (isMuted()) {
        // Unmute this and mute all others it is linked to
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
        m_player->pause();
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
        if (m_vod) {
            if (m_player->state() != StreamPlayer::State::Stopped) startVod(!isPlaying());
        } else if (isPlaying()) {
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
    placeMuteIndicator();
}

void PlayerCellWidget::hideControls()
{
    m_controlsVisible = false;
    m_controlsOverlay->hide();
    m_captions->setBottomMargin(0);
}

void PlayerCellWidget::showError(const QString& message)
{
    qCDebug(lcPlayer) << "[PlayerCell] Error:" << message;
    stopStallTimers();
    m_loadingLabel->hide();
    m_errorLabel->setText(message.endsWith("offline") ? "📺 Offline"
                          : message.contains("subscribers") ? message
                          : m_vod ? "Can't play this VOD" : "Can't play this stream");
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
    m_captions->setBottomMargin(BOTTOM_BAR_HEIGHT + (m_vod ? VOD_BAR_HEIGHT : 0));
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

    m_captions->setGeometry(rect());
    m_controlsOverlay->setGeometry(rect());
    m_controlsOverlay->raise();
    centerErrorLabel();

    placeMuteIndicator();
}

void PlayerCellWidget::placeMuteIndicator()
{
    // Upper right corner, next to the close button if there is one
    int x = width() - CORNER_MARGIN - MUTE_INDICATOR_SIZE;
    if (!m_embedded) x -= m_closeButton->width() + CORNER_MARGIN;
    m_persistentMuteIndicator->move(x, (TOP_BAR_HEIGHT - MUTE_INDICATOR_SIZE) / 2);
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
    return m_player->isMuted();
}

void PlayerCellWidget::setMuted(bool muted)
{
    m_player->setMuted(muted);

    // Update small volume mute button in bottom bar
    m_volumeMuteButton->setIcon(muted ? QIcon(":/icons/volume-mute.svg") : QIcon(":/icons/volume-high.svg"));
    m_volumeMuteButton->setStyleSheet(muted
        ? "QPushButton { background-color: transparent; border: none; } QPushButton:hover { background-color: rgba(255, 0, 0, 0.2); border-radius: 4px; }"
        : "QPushButton { background-color: transparent; border: none; } QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }");
    
    // Show/hide persistent mute indicator
    m_persistentMuteIndicator->setVisible(muted);
    m_muteIndicatorSpace->setVisible(muted);
}

float PlayerCellWidget::volume() const
{
    return m_player->volume();
}

void PlayerCellWidget::setVolume(float volume)
{
    m_player->setVolume(volume);
    m_volumeSlider->blockSignals(true);
    m_volumeSlider->setValue(qRound(volume * 100));
    m_volumeSlider->blockSignals(false);
}

void PlayerCellWidget::setInAutoMuteGroup(bool inGroup)
{
    m_inAutoMuteGroup = inGroup;
    m_autoMuteButton->setChecked(inGroup);
    updateLinkToolTips();

    auto* manager = StreamPlayerManager::instance();
    manager->setLinked(m_channel, inGroup);
    if (inGroup) {
        manager->registerAutoMuteCell(this);
        // The linked stream that already has sound keeps it
        if (manager->hasOtherUnmutedCell(this)) setMuted(true);
    } else {
        manager->unregisterAutoMuteCell(this);
    }
}

void PlayerCellWidget::updateLinkToolTips()
{
    m_autoMuteButton->setToolTip(m_inAutoMuteGroup
        ? "Linked: the red button unmutes this stream and mutes the other linked ones. Click to unlink"
        : "Link with other streams, so that only one of them has sound");
    m_persistentMuteIndicator->setToolTip(m_inAutoMuteGroup ? "Unmute, and mute the other linked streams" : "Unmute");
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
    if (m_vod) return playVod();
    if (m_currentQualityIndex >= 0 && m_currentQualityIndex < m_qualities.size()) {
        stopStallTimers();
        m_errorLabel->hide();
        showLoading("Starting playback...");
        m_player->play(QUrl(m_qualities[m_currentQualityIndex].url));
        m_reconnectTimer->start();
    }
}

void PlayerCellWidget::stop()
{
    stopStallTimers();
    m_player->stop();
    if (m_vod) m_vod->detach(this);
}

bool PlayerCellWidget::hasSound() const
{
    return !isMuted() && m_errorLabel->isHidden();
}

bool PlayerCellWidget::isPlaying() const
{
    return m_player->state() == StreamPlayer::State::Playing;
}

void PlayerCellWidget::updateControlsVisibility()
{
    m_controlsOverlay->setVisible(m_controlsVisible);
}
