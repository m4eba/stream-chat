#include "player_cell_widget.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "caption_overlay.h"
#include "core/vod_text.h"
#include "player/stream_player.h"
#include "stream_player_window.h"
#include "ui/vod/vod_timeline.h"
#include "vod/vod_session.h"
#include "vod/vod_views.h"

void PlayerCellWidget::setupVod()
{
    if (!m_vod) return;
    m_vod->attach(this);
    m_vod->load();
    addVodBar();
    setSpeed(m_vod->speed());

    connect(m_videoApi, &TwitchVideoApi::vodPlaylistReceived, this, &PlayerCellWidget::onVodPlaylistReceived);
    connect(m_kickVideoApi, &KickVideoApi::vodPlaylistReceived, this, &PlayerCellWidget::onVodPlaylistReceived);

    connect(m_player, &StreamPlayer::recordingStarted, m_vod.get(), &VodSession::setStart);
    connect(m_player, &StreamPlayer::stateChanged, this, &PlayerCellWidget::reportVodPosition);
    connect(m_player, &StreamPlayer::recordingPositionChanged, this, &PlayerCellWidget::reportVodPosition);
    connect(m_vod.get(), &VodSession::vodChanged, this, &PlayerCellWidget::updateStreamInfo);
    connect(m_vod.get(), &VodSession::seeked, this, [this](double seconds) {
        if (m_player->state() == StreamPlayer::State::Stopped) return startVod(false);
        m_player->seek(seconds);
        m_captions->restart();
        showLoading("Seeking...");
    });
}

void PlayerCellWidget::addVodBar()
{
    auto* bar = new QWidget();
    bar->setObjectName("vodBar");
    bar->setFixedHeight(VOD_BAR_HEIGHT);
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(8, 4, 8, 0);
    layout->setSpacing(4);

    const auto addSkipButton = [&](const QString& name, const QString& text, int seconds) {
        auto* button = new QPushButton(text);
        button->setObjectName(name);
        button->setToolTip(QString("%1 %2 seconds").arg(seconds < 0 ? "Back" : "Forward").arg(qAbs(seconds)));
        button->setFixedSize(36, 24);
        button->setStyleSheet(
            "QPushButton { background-color: transparent; border: none; border-radius: 4px; padding: 0; color: white;"
            " font-weight: bold; }"
            "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }");
        connect(button, &QPushButton::clicked, this, [this, seconds] { m_vod->seek(m_vod->position() + seconds); });
        layout->addWidget(button);
    };
    // An en dash, because many fonts have no minus sign. Another font would shift the text
    addSkipButton("vodBackButton", "–10", -10);
    addSkipButton("vodForwardButton", "+10", 10);

    m_vodTimeline = new VodTimeline();
    m_vodTimeline->setPosition(m_vod->position());
    connect(m_vodTimeline, &VodTimeline::clicked, m_vod.get(), &VodSession::seek);
    layout->addWidget(m_vodTimeline, 1);

    m_vodTimeLabel = new QLabel();
    m_vodTimeLabel->setObjectName("vodTime");
    m_vodTimeLabel->setStyleSheet("font-size: 12px;");
    layout->addWidget(m_vodTimeLabel);

    auto* overlay = static_cast<QVBoxLayout*>(m_controlsOverlay->layout());
    overlay->insertWidget(overlay->count() - 1, bar);
}

void PlayerCellWidget::addChatButton(QHBoxLayout* layout)
{
    m_chatButton = new QPushButton();
    m_chatButton->setObjectName("vodChatButton");
    m_chatButton->setToolTip("Show chat");
    m_chatButton->setFixedSize(28, 28);
    m_chatButton->setIcon(QIcon(":/icons/chat.svg"));
    m_chatButton->setIconSize(QSize(18, 18));
    m_chatButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }");
    connect(m_chatButton, &QPushButton::clicked, this, &PlayerCellWidget::showChat);
    layout->addWidget(m_chatButton);
}

void PlayerCellWidget::showChat()
{
    emit StreamPlayerManager::instance()->vodChatRequested(
        this, VodViews::chat(m_platform, m_channel.id(), m_vod->vod().id));
}

void PlayerCellWidget::updateVodInfo()
{
    const Vod& vod = m_vod->vod();
    m_vodTimeline->setVod(vod);
    updateVodTime();
    m_viewersLabel->setVisible(vod.start.isValid());
    m_viewersLabel->setStyleSheet("color: #adadb8; font-size: 12px;");
    m_viewersLabel->setText(vodDateText(vod));
    m_streamTitleLabel->setVisible(!vod.title.isEmpty());
    m_streamTitleLabel->setText(vod.title);
}

void PlayerCellWidget::updateVodTime()
{
    const double position = m_player->isRecording() ? m_player->recordingPosition() : m_vod->position();
    m_vodTimeline->setPosition(position);
    m_vodTimeLabel->setText(durationText(position) + " / " + durationText(qMax(position, m_vod->vod().duration)));
}

void PlayerCellWidget::reportVodPosition()
{
    updateVodTime();
    if (m_player->state() == StreamPlayer::State::Stopped) return;
    m_vod->report(this, isPlaying() ? VodSession::State::Playing : VodSession::State::Paused,
                  m_player->recordingPosition());
}

void PlayerCellWidget::onVodPlaylistReceived(const QString& vodId, const QList<StreamQuality>& qualities)
{
    if (vodId != m_vod->vod().id) return;
    showQualities(qualities);
    // Maybe this replaces a player in another window that was paused
    startVod(m_player->state() != StreamPlayer::State::Playing && m_vod->state() == VodSession::State::Paused);
}

void PlayerCellWidget::startVod(bool isPaused)
{
    const QUrl playlist(m_qualities.value(m_currentQualityIndex).url);
    if (!playlist.isValid()) return fetchStream();

    const Vod& vod = m_vod->vod();
    const bool isAtEnd = !vod.isRunning && vod.duration > 0 && m_vod->position() > qMax(0.0, vod.duration - 2);
    if (isAtEnd && !isPaused && m_player->state() == StreamPlayer::State::Stopped) return m_vod->seek(0);  // Starts again

    stopStallTimers();
    m_errorLabel->hide();
    showLoading("Starting playback...");
    m_player->playRecording(playlist, m_vod->position());
    m_captions->restart();
    if (isPaused) m_player->pause();
    m_reconnectTimer->start();
}

void PlayerCellWidget::playVod()
{
    if (m_player->state() != StreamPlayer::State::Paused) return startVod(false);
    m_player->resume();
    m_stallTimer->start();
}
