#include "stream_player.h"
#include <algorithm>
#include "core/logging.h"
#include "first_timestamp.h"
#include "mpv_widget.h"
#include "services/settings_manager.h"

StreamPlayer::StreamPlayer(MpvWidget* video, QObject* parent)
    : QObject(parent)
    , m_video(video)
{
    connect(&m_source, &HlsSource::segmentArrived, this, &StreamPlayer::onSegment);
    connect(&m_source, &HlsSource::ended, this, &StreamPlayer::onSourceEnded);
    connect(&m_source, &HlsSource::recordingStarted, this, &StreamPlayer::recordingStarted);
    connect(&m_source, &HlsSource::failed, this, [this](const QString& error) {
        stop();
        emit failed(error);
    });
    connect(m_video, &MpvWidget::partFinished, this, &StreamPlayer::onPartFinished);
    connect(m_video, &MpvWidget::positionChanged, this, &StreamPlayer::onPosition);

    m_speedTimer.setSingleShot(true);
    connect(&m_speedTimer, &QTimer::timeout, this, [this] { m_video->setSpeed(1); });
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] {
        if (m_state == State::Playing && !m_isRecording && m_reserve != SettingsManager::instance()->videoBuffer()) play(m_playlist);
    });
}

void StreamPlayer::play(const QUrl& playlist)
{
    m_isRecording = false;
    m_partStarts.clear();
    m_sound.clear();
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

void StreamPlayer::playRecording(const QUrl& playlist, double seconds)
{
    m_isRecording = true;
    m_playlist = playlist;
    m_speedTimer.stop();
    m_video->setSpeed(m_recordingSpeed);
    startAt(seconds);
    setState(State::Playing);
}

void StreamPlayer::seek(double seconds)
{
    if (m_isRecording && m_state != State::Stopped) startAt(seconds);
}

void StreamPlayer::startAt(double seconds)
{
    m_recordingPosition = m_seekTarget = m_downloadedUntil = qMax(0.0, seconds);
    m_partStarts.clear();
    m_sound.clear();
    m_decoder.reset();
    m_previousDecoder.reset();
    m_restarting = true;
    m_source.startAt(m_playlist, m_seekTarget);
    emit recordingPositionChanged(m_recordingPosition);
}

void StreamPlayer::setRecordingSpeed(double speed)
{
    m_recordingSpeed = speed;
    if (!m_isRecording) return;
    m_video->setSpeed(speed);
    holdDownload();
}

void StreamPlayer::holdDownload()
{
    m_source.setHeld(m_downloadedUntil > m_recordingPosition + DOWNLOADED_AHEAD * qMax(1.0, m_recordingSpeed));
}

void StreamPlayer::resume()
{
    if (!m_isRecording || m_state != State::Paused) return;
    m_video->setPaused(false);
    setState(State::Playing);
}

void StreamPlayer::pause()
{
    if (m_state != State::Playing) return;
    if (!m_isRecording) m_source.stop();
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
    m_sound.clear();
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
    if (std::exchange(m_soundWanted, wanted) == wanted) return;
    // What is downloaded already would have no sound for a long time
    if (wanted && !m_partStarts.isEmpty()) return seek(m_recordingPosition);
    m_decoder.reset();
    m_previousDecoder.reset();
    m_sound.clear();
}

void StreamPlayer::onSegment(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time, double start)
{
    if (beginsPart && m_isRecording) {
        const double timestamp = firstTimestamp(data).value_or(0);
        const bool skips = m_restarting && m_seekTarget > start;
        m_partStarts.insert(m_part + 1, {timestamp, start});
        beginPart(skips ? std::optional(timestamp + m_seekTarget - start) : std::nullopt);
    } else if (beginsPart) {
        beginPart();
    }
    m_pipe->write(data);
    if (m_soundWanted) decodeSound(data, beginsPart, time);
    if (!m_isRecording) return keepReserve(duration);
    m_downloadedUntil = start + duration;
    holdDownload();
}

double StreamPlayer::recordingTime(const PlayPosition& position) const
{
    const PartStart start = m_partStarts.value(position.part);
    return start.time + position.seconds - start.timestamp;
}

void StreamPlayer::onPosition(const PlayPosition& position)
{
    m_playingPart = position.part;
    if (!m_isRecording) {
        if (m_state == State::Playing) emit positionChanged(position);
        return;
    }
    if (m_state == State::Stopped || !m_partStarts.contains(position.part)) return;  // From before a seek
    m_recordingPosition = recordingTime(position);
    holdDownload();
    releaseSound();
    emit positionChanged(position);
    emit recordingPositionChanged(m_recordingPosition);
}

void StreamPlayer::onSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time)
{
    if (!m_isRecording) return emit soundDecoded(samples, position, time);
    if (!m_partStarts.contains(position.part) || recordingTime(position) < m_seekTarget - 0.5) return;
    m_sound.push_back({samples, position, time});
    releaseSound();
}

void StreamPlayer::releaseSound()
{
    const double ahead = qBound(SOUND_AHEAD, SOUND_AHEAD * m_recordingSpeed, MAX_SOUND_AHEAD);
    while (!m_sound.empty() && recordingTime(m_sound.front().position) < m_recordingPosition + ahead) {
        const Sound sound = std::move(m_sound.front());
        m_sound.pop_front();
        emit soundDecoded(sound.samples, sound.position, sound.time);
    }
}

void StreamPlayer::beginPart(std::optional<double> start)
{
    if (m_pipe) m_pipe->finish();
    m_pipe = std::make_shared<BytePipe>();
    m_video->play(++m_part, m_pipe, m_restarting, start);
    if (m_restarting) m_video->setPaused(m_state == State::Paused);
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
            QMetaObject::invokeMethod(this, [=] { onSound(samples, position, time); }, Qt::QueuedConnection);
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
