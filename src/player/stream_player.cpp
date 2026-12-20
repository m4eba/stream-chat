#include "stream_player.h"
#include <algorithm>
#include "core/logging.h"
#include "mpv_widget.h"
#include "services/settings_manager.h"

StreamPlayer::StreamPlayer(MpvWidget* video, QObject* parent)
    : QObject(parent)
    , m_video(video)
{
    connect(&m_source, &HlsSource::segmentArrived, this, &StreamPlayer::onSegment);
    connect(&m_source, &HlsSource::ended, this, &StreamPlayer::onSourceEnded);
    connect(m_video, &MpvWidget::partFinished, this, &StreamPlayer::onPartFinished);
    connect(m_video, &MpvWidget::positionChanged, this, [this](const PlayPosition& position) {
        m_playingPart = position.part;
        if (m_state == State::Playing) emit positionChanged(position);
    });

    m_speedTimer.setSingleShot(true);
    connect(&m_speedTimer, &QTimer::timeout, this, [this] { m_video->setSpeed(1); });
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] {
        if (m_state == State::Playing && m_reserve != SettingsManager::instance()->videoBuffer()) play(m_playlist);
    });
}

void StreamPlayer::play(const QUrl& playlist)
{
    m_playlist = playlist;
    m_reserve = SettingsManager::instance()->videoBuffer();
    m_reserves.clear();
    m_sinceSegment.invalidate();
    m_speedTimer.stop();
    m_video->setSpeed(1);
    m_restarting = true;
    m_source.start(playlist, m_reserve);
    setState(State::Playing);
}

void StreamPlayer::pause()
{
    if (m_state != State::Playing) return;
    m_source.stop();
    m_video->setPaused(true);
    setState(State::Paused);
}

void StreamPlayer::stop()
{
    m_source.stop();
    m_video->stop();
    m_pipe.reset();
    m_decoder.reset();
    m_previousDecoder.reset();
    setState(State::Stopped);
}

void StreamPlayer::setState(State state)
{
    if (m_state == state) return;
    m_state = state;
    emit stateChanged();
}

void StreamPlayer::setMuted(bool muted)
{
    m_muted = muted;
    m_video->setMuted(muted);
}

void StreamPlayer::setVolume(float volume)
{
    m_volume = qBound(0.0f, volume, 1.0f);
    m_video->setVolume(m_volume);
}

void StreamPlayer::setSoundWanted(bool wanted)
{
    m_soundWanted = wanted;
    if (wanted) return;
    m_decoder.reset();
    m_previousDecoder.reset();
}

void StreamPlayer::onSegment(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time)
{
    if (beginsPart) beginPart();
    m_pipe->write(data);
    if (m_soundWanted) decodeSound(data, beginsPart, time);
    keepReserve(duration);
}

void StreamPlayer::beginPart()
{
    if (m_pipe) m_pipe->finish();
    m_pipe = std::make_shared<BytePipe>();
    m_video->play(++m_part, m_pipe, m_restarting);
    if (m_restarting) m_video->setPaused(false);
    m_restarting = false;
}

void StreamPlayer::decodeSound(const QByteArray& data, bool beginsPart, const QDateTime& time)
{
    if (beginsPart && m_decoder) {
        m_decoder->finish();
        m_previousDecoder = std::move(m_decoder);
    }
    if (!m_decoder) {
        // What it decodes first belongs to this segment
        const QDateTime begin = time.isValid() ? time : QDateTime::currentDateTimeUtc();
        m_decoder = std::make_unique<SoundDecoder>(
            [this, part = m_part, begin, first = PlayPosition()](const QByteArray& samples, double seconds) mutable {
            const PlayPosition position{part, seconds};
            if (!first.isValid()) first = position;
            const QDateTime time = begin.addMSecs(qRound64(1000 * first.until(position)));
            QMetaObject::invokeMethod(this, [=] { emit soundDecoded(samples, position, time); }, Qt::QueuedConnection);
        });
        if (!beginsPart) m_decoder->write(m_source.header());
    }
    m_decoder->write(data);
}

void StreamPlayer::onSourceEnded()
{
    if (m_pipe) m_pipe->finish();
    else onPartFinished(m_part, {});
}

void StreamPlayer::onPartFinished(int part, const QString& error)
{
    if (part != m_part || m_restarting || m_state == State::Stopped) return;
    stop();
    if (error.isEmpty()) emit ended();
    else emit failed(error);
}

// Interruptions leave the player further behind, and other segments arrive later than
// the first ones did. The speed is changed so little that it isn't noticed
void StreamPlayer::keepReserve(double duration)
{
    const bool isBurst = !m_sinceSegment.isValid() || m_sinceSegment.elapsed() < duration * 500;
    m_sinceSegment.start();
    if (isBurst || m_playingPart != m_part || m_speedTimer.isActive()) return;

    m_reserves.append(m_video->bufferedSeconds());
    if (m_reserves.size() < MEASURED_SEGMENTS) return;
    const double excess = *std::min_element(m_reserves.cbegin(), m_reserves.cend()) - m_reserve;
    m_reserves.clear();
    if (qAbs(excess) <= TOLERANCE) return;
    qCDebug(lcPlayer) << "[StreamPlayer] Buffer differs by" << excess << "s";
    if (excess > MAX_EXCESS) return play(m_playlist);

    const double speed = excess > 3 ? 1.1 : excess > 0 ? 1.05 : 0.95;
    m_video->setSpeed(speed);
    m_speedTimer.start(qRound(1000 * excess / (speed - 1)));
}
